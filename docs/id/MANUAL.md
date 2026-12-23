# Manual operator dan teknisi Midea Energy Station

[English](../MANUAL.md) · **Bahasa Indonesia**

<a id="using-the-manual"></a>

## 0. Cara menggunakan manual ini

<p align="center"><img src="../assets/badges/firmware.svg" alt="Versi firmware 4.2.0-rc.13." width="182"></p>
<p align="center"><sub><b>Gambar 0.1</b> Lencana ini menunjukkan versi firmware saat ini.</sub></p>


Ikuti urutan commissioning untuk board baru. Pada stasiun yang sudah terpasang, cari pekerjaan Anda pada
tabel dan periksa mode aktif sebelum mengubah pengaturan atau membandingkan pembacaan. Tautan bagian
sama pada kedua edisi.

| Saya ingin… | Buka |
| --- | --- |
| Menentukan langkah awal | [Cara menggunakan manual ini](#using-the-manual) |
| Memahami stasiun dan alur datanya | [Gambaran umum sistem](#system-overview) |
| Memasang kabel board, meter, atau periferal | [Perangkat keras dan wiring](#hardware-and-wiring) |
| Build atau memperbarui image | [Build dan flashing](#building-and-flashing) |
| Memperbarui stasiun yang sedang beroperasi | [Memperbarui stasiun yang sudah terpasang](#update-an-installed-station) |
| Menyalakan stasiun dan memeriksa hasil baca | [Commissioning awal](#first-commissioning) |
| Menggunakan dashboard, OLED, dan rekaman kWh | [Pengoperasian harian](#daily-operation) |
| Mengatur pembacaan, rekaman per jam, atau alarm gas | [Flow meter turbin gas](#gas-flow-operation) |
| Memulihkan Wi-Fi, mengatur PEAP, atau menyiapkan HTTPS | [Jaringan dan koneksi ke website](#networking) |
| Melakukan pairing radio atau commissioning Adaptive-LoRa | [LoRa bawaan](#lora) |
| Memulihkan arsip setelah gangguan listrik atau penyimpanan | [Integritas dan pemulihan data](#data-integrity) |
| Menyelidiki gangguan Modbus atau restart | [Diagnostik dan pemecahan masalah](#diagnostics-and-troubleshooting) |
| Mencari istilah atau gambar | [Lampiran](#appendix) |

<a id="system-overview"></a>

## 1. Gambaran umum sistem

<p align="center"><img src="../assets/system-overview.svg" alt="Meter dan transceiver RS485 terhubung ke stasiun Heltec, dasbor lokal, situs web, gateway LoRa, dan DS3231." width="920"></p>
<p align="center"><sub><b>Gambar 1.1</b> Satu master Modbus RTU membaca meter yang dipilih dan melayani akses lokal serta pengiriman yang telah dikonfigurasi.</sub></p>

<p align="center"><img src="../assets/architecture.svg" alt="Dua panel tugas ESP32 yang terhubung melalui antrean perintah dan snapshot." width="920"></p>
<p align="center"><sub><b>Gambar 1.2</b> Tugas UI dan akuisisi bertukar perintah dan snapshot melalui antrean RTOS.</sub></p>


Firmware **4.2.0-rc.13** berjalan di Heltec WiFi LoRa 32 V3.4, yaitu ESP32-S3FN8 dengan flash 8 MB, RAM
internal, OLED bawaan, dan SX1262 high-band. Stasiun menjadi satu-satunya master Modbus RTU pada bus
RS485 dan mengoperasikan satu meter sesuai konfigurasi. Profil listrik mencakup Fort, Acrel ADL400,
Habuer, Acrel ACR10R-DxxTE, Acrel APM800/801/810, dan Schneider PM5100. Mode gas membaca meter turbin
dan mencatat total volume standar setiap jam.

Core 1 menguasai UART1, pengaturan tersimpan, bus RTC eksternal, dan status pencatatan. Core ini
memvalidasi respons meter sebelum menyediakan hasil baca. Core 0 menjalankan dashboard, Wi-Fi, HTTPS,
OLED, buzzer, LED, dan layanan radio yang dipilih. Kedua core bertukar salinan melalui antrean dan
mengunci sumber daya bersama. Akuisisi memakai UTC, sedangkan tanggal catatan lokal memakai WIB. Sampel
yang sah bisa langsung tampil, sementara catatan terjadwal harus memenuhi batas waktu dan lolos
verifikasi penyimpanan.

Pencatatan lokal tetap berjalan saat browser dan router terputus selama tersedia daya, jam yang sah, dan
media penyimpanan. Pengiriman ke website memerlukan build privat untuk stasiun tersebut dan sambungan
Wi-Fi. Radio yang diaktifkan mengirim melalui gateway terpisah yang kompatibel. Sampel yang tampil,
koneksi yang terautentikasi, rekaman flash yang terverifikasi, dan pengiriman yang diterima menjawab
pertanyaan commissioning yang berbeda.

[Rujukan desain](REFERENCE.md#design-decisions-and-limitations) membahas batas akuisisi dan penjadwalan.
Gunakan [catatan validasi](VALIDATION.md) untuk bukti lapangan dan [riwayat rilis](../../CHANGELOG.md)
untuk menelusuri perubahan antarbuild.

<a id="hardware-and-wiring"></a>

## 2. Perangkat keras dan wiring

<p align="center"><img src="../assets/wiring-overview.svg" alt="Wiring logis Rev.5 dengan catu daya, ground, RTC, DE dan /RE, terminal Fort, serta buzzer." width="920"></p>
<p align="center"><sub><b>Gambar 2.1</b> Pengkabelan dengan kendali arah manual menghubungkan terminal Fort 58/A dan 59/B, RTC eksternal, serta buzzer pasif ke stasiun.</sub></p>


<a id="rev-5-wiring"></a>

### Wiring Rev.5, terminal, dan pemeriksaan RTC

<p align="center"><img src="../assets/rs485-auto.svg" alt="Modul RS485 otomatis dengan TX dan RX bersilang serta GPIO arah tidak terhubung." width="920"></p>
<p align="center"><sub><b>Gambar 2.2</b> Modul arah otomatis yang didukung memakai sambungan silang TXD dan RXD serta membiarkan GPIO arah eksternal tidak tersambung.</sub></p>


Gunakan USB atau catu DC 5 V terisolasi untuk perfboard. Jauhkan 220 VAC dari perfboard dan biarkan area
HLK yang belum dirutekan tanpa tegangan. Gunakan Heltec sebagai satu-satunya master pada bus RS485.

Baca tabel dari sisi komponen dengan USB di kanan. Penomoran JP3 mengacu pada skematik referensi Heltec
V3.2. Koordinat pad mengikuti gambar perfboard Rev.5 milik pemilik, dengan baris A sampai AA dan kolom 1
sampai 22. Cocokkan dengan board V3.4 sebelum menyolder. Saat mengubah wiring Rev.3, lepaskan kabel lama
dari GPIO47 dan GPIO48. Diagram menunjukkan koneksi logis. Label 3V3 dan GND yang berulang menandai
jalur bersama. Periksa label modul sebelum menyolder.

| Sinyal Heltec | Sinyal modul | Pad Rev.5 |
| --- | --- | --- |
| GPIO42 UART1 TX (JP3.7) | RS485 DI | J16 → K1 |
| GPIO40 UART1 RX (JP3.9) | RS485 RO | J14 ← K4 |
| GPIO41 arah (JP3.8) | RS485 DE dan /RE disatukan | J15 → K2/K3 |
| GPIO6 I²C SDA (JP3.17) | DS3231 SDA | J6 ↔ P13 |
| GPIO7 I²C SCL (JP3.18) | DS3231 SCL | J5 → Q13 |
| GPIO5 PWM (JP3.16) | I/O modul buzzer pasif | J7 → W13 |
| 3V3 | VCC RS485, DS3231 dan buzzer | J21 → AA4, O13, X13 |
| GND | GND RS485, DS3231 dan buzzer | J22 → AA1, N13, V13 |
| Catu DC 5 V terisolasi opsional | 5V dan GND Heltec | A21 dan A22 |

Pasang resistor pull-down 10 kΩ dari GPIO41 (DE dan /RE) ke GND. Resistor ini menjaga transceiver tetap
dalam mode terima saat ESP32-S3 reset, sebelum firmware menarik pin ke LOW. GPIO40 sampai GPIO42 adalah
pin JTAG pad ESP32-S3. Pin tersebut berfungsi sebagai GPIO selama JTAG memakai USB bawaan, yang
merupakan pengaturan default. GPIO47 dan GPIO48 gagal uji loopback level dan UART pada board stasiun
sehingga tidak boleh dipakai.

Gunakan transceiver RS485 yang sudah dikonfirmasi kompatibel dengan 3,3 V dan modul buzzer pasif tiga
pin dengan rangkaian inputnya sendiri. GPIO5 memainkan melodi singkat saat mulai dan alarm dua nada yang
berselang. Buzzer aktif dapat berbunyi putus-putus dengan frekuensinya sendiri. Firmware tidak dapat
mendeteksi jenis modul. Modul yang terpasang dipicu level LOW: modul berbunyi selama inputnya LOW. Pada
Rev.5 firmware membuat GPIO5 HIGH sebagai langkah pertama `setup()` dan memakai output PWM terbalik,
sehingga diam berarti HIGH tetap dan nada berupa gelombang kotak. Di antara reset dan langkah pertama
itu pin mengambang sesaat. Jika modul berbunyi singkat saat reset atau flashing, pasang pull-up 10 kΩ
dari input modul ke 3V3. DS3231 bekerja pada alamat 0x68 dan menyimpan UTC. SQW dan 32K tidak perlu
disambungkan. Gunakan catu DC terisolasi atau USB. Area HLK yang belum dirutekan harus tetap tanpa
tegangan.

Pada Fort, sambungkan A ke terminal **58/A** dan B ke **59/B**. Jangan sambungkan **70/COM** ke jalur
RS485 karena terminal itu merupakan common input sakelar. Gunakan
[referensi terminal](REFERENCE.md#meter-profiles) untuk meter lain.

Status `rtc_not_responding` berarti DS3231 tidak mengirim ACK untuk alamat 0x68. Periksa tegangan 3,3 V
pada VCC, GND bersama, SDA di GPIO6, SCL di GPIO7, dan resistor pull-up modul. `i2c_bus_unavailable`
menunjukkan bahwa stasiun tidak dapat menginisialisasi bus RTC. `i2c_read_failed` menunjukkan bahwa
modul mengirim ACK, tetapi pembacaan register gagal. Setelah gagal, stasiun menunggu 5, 10, 20, 40, 80,
160, lalu 300 detik sebelum mencoba lagi. Pembacaan yang berhasil mengembalikan interval normal. Stasiun
dapat mencatat dengan sinkronisasi waktu jaringan terbaru saat RTC tidak tersedia. Pencatatan terjadwal
dijeda jika kedua sumber waktu tidak dapat digunakan.

Untuk flow meter turbin gas, gunakan rangkaian Rev.5 yang sama. Hubungkan A ke A dan B ke B.
[Panduan flow meter](#gas-flow-operation)

Driver manual memberi waktu 100 µs sebelum TX, menunggu UART selesai sebelum melepas jalur, lalu memberi
waktu 100 µs setelah kembali ke RX. Untuk [modul otomatis](../assets/rs485-auto.svg), pilih Automatic.
Sambungkan input TTL modul ke GPIO42 dan output TTL ke GPIO40. Biarkan GPIO41 terbuka.

OLED memakai GPIO17 SDA, GPIO18 SCL, GPIO21 reset, dan GPIO36 untuk Vext. Tombol USER bawaan memakai
GPIO0. Tekan setelah reset untuk UI atau pemulihan karena level saat reset menentukan mode boot. LED
status Wi-Fi bawaan memakai GPIO35. Lihat
[skematik pabrikan](https://resource.heltec.cn/download/WiFi_LoRa_32_V3/schematic/WiFi_LoRa_32_V3.2_Schematic_Diagram.pdf)
dan [sambungan LoRa bawaan](#raw-lora-and-antenna).

<a id="wiring-netlists"></a>

### Netlist wiring dan pemeriksaan komponen

Penetapan pin diperiksa terhadap [HeltecBoardPins.h](../../firmware/lib/FortMeter/src/HeltecBoardPins.h)
yang dipakai aplikasi dan sketch mandiri. GPIO47 dan GPIO48 berada pada domain VDD_SPI.
[Catatan validasi](VALIDATION.md#wiring-rev5-untuk-420-rc9) memuat hasil uji kedua pin tersebut dan pin
penggantinya. Satukan DE dan /RE di modul agar GPIO41 HIGH mengaktifkan TX dan LOW mengembalikan RX.
Bila rangkaian memakai transistor diskret, periksa letak basis, kolektor, dan emitor sesuai nomor
komponen dan kemasannya sebelum menyolder.

| Gambar atau netlist | Kegunaan |
| --- | --- |
| [Netlist Rev.5](../wiring-netlist.csv) | Cocokkan 3V3 dan GND bersama, arah UART, RTC, serta buzzer dengan diagram wiring. |
| [Gambar modul otomatis](../assets/rs485-auto.svg) | Periksa opsi wiring untuk modul yang mengatur arah sendiri. |
| [Gambar Acrel ADL400](../assets/wiring-acrel-adl400.svg) dan [netlist](../wiring-acrel-adl400.csv) | Cocokkan label terminal dengan meter yang terpasang. |
| [Gambar Habuer](../assets/wiring-habuer.svg) dan [netlist](../wiring-habuer.csv) | Ikuti label A/B pada meter yang terpasang. |
| [Netlist LoRa bawaan](../wiring-lora.csv) | Kenali sambungan radio yang sudah dipakai pada board. |

[Pindaian manual Fort](../../Fort%20Power%20Meter_User%20Manual_compressed.pdf) merupakan rujukan utama
terminal Fort. Buka [rujukan profil](REFERENCE.md#meter-profiles) yang sesuai sebelum menyambungkan A/B
pada model lain.

<a id="building-and-flashing"></a>

## 3. Build dan flashing

<p align="center"><img src="../assets/build-pipeline.svg" alt="Versi Core dan platform, pemeriksaan cache SDK, dan keempat offset flash." width="920"></p>
<p align="center"><sub><b>Gambar 3.1</b> Toolchain dengan versi terkunci memakai ulang cache SDK yang cocok dan menghasilkan image untuk offset flash yang tercantum.</sub></p>


<a id="compatible-target"></a>

### Target dan migrasi yang didukung

Firmware **4.2.0-rc.13** memakai **Heltec WiFi LoRa 32 V3.4**, ESP32-S3FN8 dengan flash QIO 8 MB tanpa
PSRAM. Layout DevKit sebelumnya melampaui kapasitas Heltec. Ekspor arsip dan catat konfigurasi dari
board lama sebelum mencabutnya. Lakukan [konfigurasi awal](#first-startup) pada Heltec. MAC pabrik
menentukan SSID AP dan hostname baru.

<a id="build-and-upload-with-platformio"></a>

### Build dan upload dengan PlatformIO

Untuk VS Code, pasang ekstensi PlatformIO IDE dan buka folder `firmware` di repo ini sebagai proyek.
Pada pemasangan baru, jalankan dahulu `python tools/setup-core.py` dari
**terminal komputer di root repo** untuk menyiapkan pioarduino Core dengan versi yang ditentukan proyek.
Mulai ulang VS Code agar ekstensi memakai Core tersebut. Jika ekstensi memilih Core lain, nonaktifkan
**Use Builtin PIO Core** di pengaturan workspace dan arahkan **Custom PATH** ke folder yang berisi
executable `pio` yang sesuai (`%USERPROFILE%\.platformio\penv\Scripts` pada instalasi Windows standar).
Tutup monitor yang memakai port CP2102, lalu pilih
**PlatformIO → Project Tasks → heltec_v3 → General → Upload**. Tugas Upload mengompilasi firmware dan
menulis image ke papan.

Proyek ini menetapkan platform pioarduino `55.03.311` dengan Arduino `3.3.11`. Build pertama setelah
perubahan `custom_sdkconfig`, `custom_component_add` atau flag build SDK mengompilasi ulang SDK dan
dapat memakan waktu sekitar 30 menit. Biarkan build selesai saat PlatformIO sedang memasang paket. Build
proyek yang memakai platform `espressif32` berbeda di direktori Core PlatformIO terpisah. Contohnya,
UNILAND Gas Flow Monitor mandiri memakai `espressif32@6.9.0` dengan Arduino `2.0.17` dan menyimpan
paketnya di `%USERPROFILE%\.platformio-gasflow`. Batasi override direktori pada proyek yang
membutuhkannya. Direktori paket bersama dapat menyebabkan framework atau alat upload Energy Station
terganti oleh versi dari proyek lain.

`setup-core.py` menolak mengganti instalasi PlatformIO Core yang berbeda. Jika direktori saat ini
sudah berisi Core lain seperti 6.2.0, tetapkan `PLATFORMIO_CORE_DIR` ke direktori terpisah untuk Energy Station,
jalankan ulang skrip dari root repo, lalu arahkan VS Code ke Core tersebut.

Untuk menjalankan alur yang sama di luar VS Code, gunakan perintah berikut dari
**terminal komputer di root repo**.

```text
python tools/setup-core.py
pio run -d firmware -e heltec_v3
pio run -d firmware -e heltec_v3 -t upload
pio device monitor -d firmware -e heltec_v3
```

Jika perintah PIO belum tersedia, jalankan `-m platformio` dengan interpreter yang ditampilkan setup.
Cache SDK memverifikasi Mbed TLS di RAM internal, validasi tanggal sertifikat, trust bundle, dan key
usage.

USB-C bawaan melalui CP2102. Baca log di 115200 baud. Untuk masuk bootloader manual, tahan USER sambil
menekan RESET, lalu lepas USER. Biarkan USER terlepas saat reset normal.

<a id="sdk-cache-and-windows"></a>

### Cache SDK dan pemulihan di Windows

Selain membangun aplikasi, build pertama mengunduh komponen dengan versi tetap dan mengompilasi SDK.
Build yang berhasil menampilkan
**PASS: verified Heltec SDK cache, certificate date checks and internal TLS allocator**. Cache berada di
`midea-sdk-cache` dalam direktori Core PlatformIO. Jalur lengkap cache ini harus bebas spasi. Build
berikutnya memakai cache selama opsi build dan hash SDK terpasang masih cocok. Perubahan platform,
board, opsi SDK, daftar komponen, flag build, varian, atau konfigurasi flash memilih kunci cache lain.
Verifikasi cache juga gugur jika konfigurasi cache hilang atau paket SDK global berubah. Lihat masukan
dan pemeriksaannya pada [skrip bootstrap SDK](../../tools/sdk_bootstrap.py).

Jika Windows menampilkan **Error removing framework libs**, tutup VS Code dan monitor serial. Tunggu
antivirus selesai memeriksa direktori framework PlatformIO agar kuncinya terlepas. Buka terminal
komputer baru, pastikan Core yang dipilih benar, lalu ulangi build. Gunakan direktori Core terpisah
untuk proyek dengan platform berbeda agar paket framework satu proyek tidak tertimpa oleh proyek lain.

Untuk mengalihkan hasil upload ke file di Windows, atur `$env:PYTHONUTF8 = '1'` di terminal komputer
PowerShell sebelum menjalankan PlatformIO atau esptool. `$env:PYTHONIOENCODING = 'utf-8'` menetapkan
encoding keluaran konsol Python secara eksplisit, seperti pada contoh flash komponen.

<a id="release-images"></a>

### Image rilis

| File | Offset | Fungsi |
| --- | --- | --- |
| `energy-station-factory.bin` | 0x0000 | Image gabungan untuk deployment pertama |
| `energy-station-app.bin` | 0x10000 | Aplikasi untuk layout yang cocok dengan slot boot app0 |
| `bootloader.bin` | 0x0000 | Komponen bootloader |
| `partitions.bin` | 0x8000 | Tabel partisi Heltec 8 MB |
| `boot_app0.bin` | 0xE000 | Pemilihan slot awal |

[Tabel partisi Heltec](../../firmware/heltec_8mb.csv) menempatkan LittleFS pada `0x610000` sampai `0x7EFFFF`.
Untuk pembaruan rutin dengan layout ini, ekspor CSV arsip dan gunakan perintah PlatformIO `-t upload` di
atas. PlatformIO menulis bootloader, tabel partisi, pemilihan aplikasi awal, dan aplikasi pada area
terpisah di bawah LittleFS. Biarkan opsi **Erase All Flash Before Sketch Upload** di Arduino IDE pada
**Disabled**. Nonaktifkan juga penghapusan seluruh chip pada alat flash lain. Hindari PlatformIO
`-t erase`, esptool `erase-flash` atau `write-flash --erase-all`, dan `-t uploadfs` pada stasiun yang
datanya masih diperlukan.

Untuk pembaruan manual, tulis image aplikasi saja pada `0x10000` jika layout Heltec yang sesuai sudah
menjalankan app0. Gunakan image factory gabungan untuk pemasangan pertama. Image itu berakhir di akhir
aplikasi, di bawah LittleFS, tetapi area padding-nya melintasi NVS dan dapat menghapus pengaturan,
kredensial, dan checkpoint tersimpan. Jika menggunakan tabel partisi bawaan Arduino IDE, jalankan
[sketch diagnostik](#install-fortserialdebug) pada papan terpisah.

<a id="flash-prebuilt-components-with-esptool-5"></a>

#### Flash komponen rilis siap pakai dengan esptool 5

Perintah di bawah menulis empat file dan tidak cocok untuk stasiun yang sedang beroperasi. Untuk kasus itu,
ikuti [Memperbarui stasiun yang sudah terpasang](#update-an-installed-station).

Jika PlatformIO Upload tidak tersedia, gunakan empat file komponen dari satu paket rilis. Tutup monitor
serial lalu buka **terminal PowerShell di komputer, di folder yang berisi file `.bin`**
(`output/firmware` di dalam ZIP rilis yang sudah diekstrak). Ganti `COM5` dengan port CP2102 Heltec.
Contoh ini memakai interpreter Python dari instalasi standar Core Energy Station dan memeriksa bahwa
interpreter menjalankan esptool 5 sebelum menulis ke flash. Jika esptool 5 terpasang di environment
Python lain, gunakan path interpreter dari environment tersebut.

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

Untuk memperbarui aplikasi saja pada layout dan slot boot yang cocok, sisakan pasangan `0x10000`,
`energy-station-app.bin` di `$flashArgs`. Saat mengalihkan output ke file log, atur
`PYTHONIOENCODING=utf-8` sebelum menjalankan esptool agar Windows dapat menulis karakter indikator
progres. Ganti pemanggilan esptool dan pemeriksaan status di atas dengan baris berikut.

```powershell
$env:PYTHONIOENCODING = 'utf-8'
& $pioPython -m esptool @flashArgs *> flash.log
if ($LASTEXITCODE -ne 0) { throw 'Upload dengan esptool gagal. Lihat flash.log.' }
```

Penghapusan seluruh chip membuat LittleFS kosong. Sebelum 4.2.0-rc.3, firmware melaporkan kegagalan
mount pada partisi kosong hingga partisi tersebut diinisialisasi. Pada layout DevKit 16 MB sebelumnya,
LittleFS dimulai di `0xC90000`. Mengganti tabel partisi tidak memindahkan arsip tersebut. Jalur
pembaruan Heltec yang didukung tidak menjelaskan kegagalan mount berulang pada volume yang sudah ada.
Simpan log upload dan status penyimpanan saat boot, lalu ikuti
[pemulihan penyimpanan](#dashboard-storage-recovery) sebelum memformat.

<a id="update-an-installed-station"></a>

### Memperbarui stasiun yang sudah terpasang

Stasiun yang terpasang menyimpan rekaman, pengaturan, dan wiring yang sesuai dengannya. Ikuti urutan ini
dan berhenti pada langkah pertama yang gagal. Bawa esptool 5, driver CP2102, image baru, image lama, URL
endpoint, dan file root CA, karena lokasi mungkin tidak memiliki internet.

Jangan flash atau restart di sekitar jam penuh pada stasiun gas, atau di sekitar checkpoint terjadwal pada
stasiun listrik. Pembacaan yang terlewat pada saat itu tidak dapat diambil kemudian. Mulailah segera
setelah satu rekaman tersimpan.

1. **Versi dan kabel.** Baca `[Boot] Energy Station ...` pada OUTPUT Arduino IDE Serial Monitor, 115200 baud. Lalu periksa kabel RS485. Sejak 4.2.0-rc.9 stasiun memakai GPIO40 untuk RO, GPIO42 untuk DI, dan GPIO41 untuk DE dan /RE, dengan pull-down 10 kΩ pada GPIO41. Sebelumnya stasiun memakai GPIO48, GPIO47, dan GPIO4. Papan dengan kabel lama kehilangan meter setelah pembaruan. Ubah kabelnya ke [Rev.5](#rev-5-wiring) pada kunjungan yang sama, atau jangan perbarui stasiun itu.
2. **Status dan CSV.** Sambungkan ke access point stasiun. Catat `iot.lastAckDay`, `iot.lastAckSlot`, dan `iot.trendQueued` jika ada, dari `/api/status`. Unduh CSV arsip. Tutup halamannya.
3. **Image lama.** Tutup Serial Monitor. Baca isi lama dari papan dengan perintah pertama di bawah. Salinan ini juga memuat rekaman dan pengaturan, dan stasiun tidak merekam selama perintah berjalan. File ini berisi kunci perangkat dan kata sandi Wi-Fi, jadi simpan secara privat.
4. **Image baru.** Tulis hanya aplikasi pada `0x10000` dengan perintah kedua.
5. **Log boot.** Cari `[Storage] LittleFS mount=OK`. Stasiun dengan endpoint privat juga harus menampilkan `[IoT] website endpoint set over USB, trust=private CA`.
6. **Meter dan jam.** Nilai live dan total pada OLED harus masuk akal, dan waktunya harus benar.
7. **Wi-Fi.** Halaman jaringan pada OLED harus menampilkan alamat dari jaringan lokasi. Jika PEAP melaporkan sertifikat server berubah, [setujui sertifikat itu](#trust-the-first-server-certificate) melalui access point stasiun.
8. **Endpoint, jika perlu.** Build sebelum 20 Desember 2026, termasuk rc.7 dan rc.12 yang dirilis, tidak dapat menyimpan endpoint. Setelah build seperti itu, atau jika baris pada langkah 5 tidak ada atau menyatakan endpoint tidak valid, masukkan kembali endpoint sesuai [Endpoint website privat lewat USB](#private-website-endpoint). `website-probe` harus melaporkan `http=405`.
9. **Pemeriksaan awal.** Jalankan pemeriksaan 1 sampai 7 dari [board checklist](../../agentic/workflows/board-checklist.md). Kartu yang benar di website harus menjadi Connected.
10. **Satu jam penuh.** Tetap di lokasi sampai konsol menampilkan `saved UTC hour` dan kartu di website menampilkan jam itu. Pada stasiun listrik, tunggu checkpoint terjadwal berikutnya.

Jalankan kedua perintah di **terminal PowerShell di komputer**. Ganti `COM5` dan nama file.

```powershell
$pioPython = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\python.exe'
& $pioPython -m esptool --chip esp32s3 --port COM5 --baud 460800 read-flash 0 0x800000 old-full.bin
```

```powershell
& $pioPython -m esptool --chip esp32s3 --port COM5 --baud 460800 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x10000 station-private-app.bin
```

**Gunakan image privat milik stasiun ini.** ID perangkat dan kuncinya dikompilasi ke dalam image, jadi
setiap stasiun memerlukan file sendiri. Beri label pada file, karena konsol tidak menampilkan ID
perangkat. File rilis `energy-station-app.bin` tidak memuat header privat, dan stasiun yang
menjalankannya berhenti mengirim data ke website.

**Jangan gunakan perintah empat file, image factory, atau opsi erase di sini.** Image factory dan
penghapusan flash merusak pengaturan yang tersimpan.

**Jangan tekan USER saat stasiun mulai menyala.** Jika OLED menampilkan `Storage not ready` dan
`Hold USER for 5 sec`, jangan tahan tombol itu dan jangan pilih Format di dashboard. Keduanya menghapus
rekaman yang tersimpan. Pasang kembali image lama dan ikuti
[pemulihan penyimpanan](#dashboard-storage-recovery).

Untuk kembali, tulis aplikasi lama ke `0x10000`. Jika Anda hanya memiliki salinan penuh, baca aplikasinya
dari papan sebelum langkah 4 dengan `read-flash 0x10000 0x300000 old-app.bin`. Kembali ke build sebelum
rc.9 juga memerlukan kabel lama.

<a id="rebuild-a-release"></a>

### Membuat paket rilis

Setelah perubahan dashboard, jalankan `npm ci`, `npm run build:web`, dan `npm run check:web` dengan Node
24.22.1. Build firmware dari source bersih tanpa header kredensial IoT lokal. Jalankan
`python tools/package.py` dari **terminal komputer di root repo** untuk menghasilkan ZIP, binary, dan
manifest SHA-256 di `output/releases`. [Diagnostik mandiri](#install-fortserialdebug) memakai target
hardware dan library FortMeter yang sama.

<a id="build-dependencies"></a>

### Versi dependensi dan lisensi build

Versi build yang dipatok adalah pioarduino 55.03.311, PlatformIO Core 6.1.19, Arduino ESP32 3.3.11, dan
ESP-IDF 5.5.5, dengan komponen ESP-IDF espressif/esp-dl dipatok ke 3.3.15 karena 3.3.16 membuat build
SDK dari awal gagal. Pustaka yang digunakan adalah ModbusMaster 2.0.1 + fort.1, Adafruit SSD1306 2.5.13,
GFX 1.11.11, BusIO 1.17.0, RTClib 2.1.4, ArduinoJson 7.3.1, RadioLib 7.8.1, dan
[Adaptive-LoRa (salinan upstream, GPL-3.0-only, c95ee94)](#adaptive-lora).

[Arsitektur](REFERENCE.md#design-decisions-and-limitations) · [OLED dan USER](#oled-and-user-button) ·
[Protokol gateway](REFERENCE.md#lora-wire-protocol) · [Diagnostik mandiri](#install-fortserialdebug) ·
[Riwayat rilis](../../CHANGELOG.id.md)

Kode asli proyek memakai GPL-3.0-only. Lihat [LICENSE](../../LICENSE) dan
[pemberitahuan pihak ketiga](../../NOTICE).

<a id="first-commissioning"></a>

## 4. Commissioning awal

<p align="center"><img src="../assets/boot-flow.svg" alt="Urutan startup yang mencakup OLED, penyimpanan, AP, dan dua loop tugas." width="920"></p>
<p align="center"><sub><b>Gambar 4.1</b> Saat menyala, stasiun menahan gambar awal OLED, memeriksa penyimpanan, mengaktifkan AP, dan memulai akuisisi.</sub></p>

<p align="center"><img src="../assets/oled-boot.svg" alt="Simulasi gambar pembuka monokrom dari firmware." width="920"></p>
<p align="center"><sub><b>Gambar 4.2</b> Render representatif ini menampilkan ulang bitmap pembuka logis berukuran 128 × 64 sebelum layar pemuatan.</sub></p>


<a id="first-startup"></a>

### Penyalaan pertama dan pengaturan meter

1. Sambungkan HP ke **Midea Engineering-XXXXXXXXXXXX** dengan kata sandi **betahdijre12345**, lalu buka **http://192.168.4.1**. Akhiran SSID adalah ID perangkat dari pabrik. Pilih **EN / ID** di bagian atas dashboard untuk mengganti bahasa.
2. Buka **Koneksi meter → Mode meter**, pilih jenis meter, lalu simpan. Untuk **Meter listrik**, pilih model yang terpasang, isi alamat dan format serial dari menu meter, pilih **Arah manual** untuk Rev.5, lalu simpan koneksinya. Unit baru memerlukan penyimpanan ini sebelum mulai membaca. ACR dan APM juga perlu ikatan ke perangkat tersimpan yang sudah diverifikasi. [Profil meter](REFERENCE.md#meter-profiles) · [Pencarian dan pengikatan perangkat](#meter-discovery)
3. Untuk **Flow meter turbin gas**, isi ID, baud, dan interval polling. Simpan, lalu bandingkan debit serta total di dashboard dengan tampilan meter. Atur skala dial dan aktifkan alarm sesuai kebutuhan instalasi. [Pengaturan flow meter](#select-and-read-the-meter)
4. Periksa waktu dan status penyimpanan sebelum mengandalkan pencatatan terjadwal. Jika arsip gagal dimuat, coba muat ulang dan restart dari dashboard. Format menghapus arsip LittleFS. Dashboard meminta konfirmasi tertulis setelah mount gagal atau boot melaporkan `no_superblock`. Tersedia juga prosedur konfirmasi fisik. [Pemulihan penyimpanan](#dashboard-storage-recovery)
5. Jika stasiun restart tanpa diduga, buka **Device** dan baca alasan reset. Catatan crash tersimpan menampilkan task yang mengalami fault beserta backtrace, dan core dump dapat diunduh dari access point stasiun. [Diagnosis crash](#crash-diagnosis)

Build standar memakai akhiran Device ID dari MAC pabrik lengkap. SSID lama Midea Engineering AP tersedia
bila opsi build untuk nama lama sengaja dipilih. Setelah mengganti Wi-Fi, gunakan IP aktif pada halaman
WI-FI / LORA di OLED untuk membuka kembali dashboard.

<a id="commissioning-evidence"></a>

### Bukti commissioning untuk model terpasang

Mulai dari model dan setelan serial yang terpasang. Untuk Fort, gunakan transceiver manual Rev.5 dengan
GPIO41 sebagai kendali arah. Periksa pembacaan meter yang terpasang dengan sketch ModbusMaster mandiri
dan catat hasilnya. [Profil meter listrik](REFERENCE.md#meter-profiles) ·
[Pengaturan flow meter](#gas-flow-operation)

<a id="bench-checks"></a>

### Uji meja sebelum ke panel

Nyalakan Heltec tanpa Serial Monitor, masuk ke AP, lalu periksa versi firmware dan target pada footer.
Uji OLED, USER dan buzzer pasif. Jika arsip gagal dimuat, mulai dari pemulihan melalui dashboard pada
[pemulihan storage](#storage-after-a-power-cut).

Saat A/B dilepas, jalankan diagnostik terbatas dan simpan hasilnya. RX pada kondisi itu berasal dari
jalur lokal. Untuk uji loopback UART Rev.5, lepas kabel TTL modul dan hubungkan TX GPIO42 ke RX GPIO40
sementara. Hasilnya harus dikenali sebagai echo request dan ditolak. Lepas jumper dan sambungkan lagi
modul sebelum menguji meter.

<a id="fort-connection-and-scaling"></a>

### Meter Fort

Ikuti [wiring Rev.5](#rev-5-wiring), lalu samakan ID, baud, dan parity dengan CONi. Jalankan setiap
perintah di tabel melalui **Input perintah + Jalankan perintah** di web. Simpan **OUTPUT** yang memuat
TX/RX mentah serta hasil 0x00 pada probe 0x0058. Salin hasil itu ke chat bantuan jika diperlukan.

| Perintah | Yang dibandingkan |
| --- | --- |
| `status`, lalu `intermediate` | Format, arah, dan hasil probe intermediate |
| `reg 0042 2`, `reg 006A 2`, `reg 0080 1` | Tegangan, daya, dan frekuensi dengan halaman meter yang sesuai |
| `reg 0082 2` | Counter impor sekunder. Periksa pembilang PT, penyebut PT, dan CT secara terpisah. |
| `primary` | Kandidat urutan word float dengan hasil meter fisik |

Exception dengan CRC sah membuktikan kontak protokol. Penerimaan data dan skala memerlukan balasan
register sah dan pembandingan dengan meter.

<a id="choosing-a-power-profile"></a>

### Menentukan profil listrik produksi

Cocokkan profil yang dipilih dengan halaman tampilan meter yang sesuai. Konversi counter sekunder dengan
rasio berbeda dari pembacaan total yang sudah dihitung meter. Rujukan teknis menjelaskan peta register,
penskalaan, dan batas revisi yang didukung.

| Profil | Pemeriksaan di panel |
| --- | --- |
| [Fort](REFERENCE.md#fort) | Cocokkan CONi dan bandingkan counter sekunder beserta rasionya dengan tampilan Fort yang sesuai. |
| [Acrel ADL400](REFERENCE.md#acrel-adl400) | Pilih profil ADL400 yang berlaku dan bandingkan total kWh. Rekaman forward lama tetap memakai basis aslinya. |
| [Acrel ACR dan APM](REFERENCE.md#acrel-acr-and-apm) | Kaitkan meter dengan perangkat bernama yang terverifikasi dan cocokkan hasil baca kandidat dengan tampilan fisik. |
| [Habuer](REFERENCE.md#habuer) | Periksa setiap pembacaan terpisah yang wajib dan bandingkan total dari meter. |
| [Schneider PM5100](REFERENCE.md#schneider-pm5100) | Bandingkan kWh aktif Delivered + Received untuk rekaman baru. Histori Delivered tetap memakai basis aslinya. |

<a id="scan-checks"></a>

### Pemeriksaan scan

Uji ID yang diketahui pada format tersimpan sebelum memperluas rentang. Hasil memerlukan dua transaksi
sah, tidak diterapkan otomatis dan mempertahankan direction saat disimpan. Pembatalan perlu memutus
penantian dan memulihkan koneksi. Counter error tidak dipakai sebagai sensor hadirnya komponen.

<a id="scheduled-intervals-and-recovery"></a>

### Pemeriksaan interval terjadwal dan pemulihan

Benarkan waktu HP sebelum sinkronisasi, lalu periksa WIB terhadap RTC serta setelah restart. Catat batas
interval pagi/petang yang lengkap, interval yang sengaja terputus dan pelestarian baris lengkap. RTC
invalid, perubahan rasio, gap atau reset counter tidak boleh menghasilkan konsumsi lengkap. Ekspor CSV
serta pemulihan backup saat uji putus daya perlu diverifikasi secara terencana.

<a id="checkpoint-acceptance"></a>

### Penerimaan checkpoint

Sebelum penerimaan di lapangan, cocokkan tanggal RTC serta WIB dengan acuan operator/meter. Biarkan
logger menyala melewati checkpoint nyata dengan HP terputus dan router tidak tersedia, kemudian
hubungkan belakangan untuk membandingkan angka kumulatif tersimpan, timestamp aktual serta CSV dengan
observasi meter. Sepuluh jadwal diuji lewat injeksi jam pada tes native, tanpa memundurkan jam produksi
untuk membuat rekaman lampau.

Setelah mengekspor rekaman hari uji, lakukan power-cycle terencana dan periksa bahwa baris tersimpan
tidak berubah. Meter yang tidak tersedia sepanjang jendela lima detik harus menghasilkan Terlewat, bukan
angka yang diambil belakangan. Periksa arsip saat hari berganti, unduhan hari sebelumnya, tanggal pada
kedua halaman capture OLED serta peringatan storage tanpa menimpa hari yang belum diarsipkan.
Pemeriksaan fisik ini melengkapi tes CRC/fault native dan mock browser.

<a id="acceptance-record"></a>

### Catatan penerimaan

Simpan versi/commit, modul dan mode wiring, setting meter, word mentah, perbandingan display, RTC,
sampel interval/CSV serta headroom heap/stack. Persentase core merupakan bantuan sampling tick, bukan
profiler instruksi, dan latensi beberapa klien AP tetap perlu diuji pada perangkat.
[VALIDATION](VALIDATION.md) memisahkan penerimaan tersebut dari hasil compiler/native/browser lokal.

Dari panel Wi-Fi web, uji AP, client dan mode gabungan pada jaringan 2,4 GHz yang diketahui. Catat IP
DHCP, tenggang AP 15 detik pada mode client serta fallback saat router diputus. Periksa pemakaian ulang
password, penolakan kredensial invalid, pemulihan setelah reboot dan subnet router yang bertabrakan
dengan 192.168.4.0/24. Pastikan polling UART berjalan selama reconnect lalu kembalikan mode deployment
yang dipilih.

Pada mode gabungan, ulangi uji dengan router yang memakai kanal berbeda dari kanal awal AP perangkat,
yaitu kanal 6. Catat apakah ponsel dapat mengikuti perpindahan kanal atau perlu tersambung kembali.
Hubungkan empat klien AP, lalu coba sambungkan perangkat kelima sebelum mengosongkan satu slot. Pastikan
ponsel dapat membuka dashboard lokal setelah memilih untuk tetap terhubung meski jaringan tidak memiliki
internet. Jika perangkat reset saat ada lalu lintas Wi-Fi, catat alasan reset pada log boot dan periksa
catu daya di papan selama pengujian. Firmware memakai daya pancar Wi-Fi bawaan SDK.
[Koneksi dan pemulihan dashboard](#reach-the-application)

Atur screensaver OLED ke sepuluh detik dan tunggu animasinya. Tahan USER lebih dari 900 ms untuk
membangunkan layar dan periksa bahwa mute serta navigasi tetap pada keadaan semula. Lepas dan tekan USER
lagi untuk menguji fungsi biasa. Periksa rotasi, penyimpanan waktu idle setelah reboot, dan opsi
menonaktifkan animasi. Periksa akses dashboard serta akuisisi selama satu putaran animasi.

<a id="verify-the-integrated-installation"></a>

### Memeriksa instalasi terpadu

Periksa versi firmware di footer. Cocokkan pembacaan yang diterima dengan meter fisik, uji Hentikan dan
Lanjutkan saat terjadi timeout, lalu periksa ekspor dan mode Wi-Fi yang dipilih. Untuk mode client, uji
pemulihan AP saat router terputus. Catat hasil lapangan terpisah dari uji perangkat lunak.
[Hasil verifikasi](VALIDATION.md)

<a id="daily-operation"></a>

## 5. Pengoperasian harian

<p align="center"><img src="../assets/checkpoint-schedule.svg" alt="Linimasa WIB dengan lima waktu pagi dan lima waktu sore untuk pembacaan kumulatif kWh." width="920"></p>
<p align="center"><sub><b>Gambar 5.1</b> Sepuluh checkpoint WIB menerima pembacaan yang lolos validasi dalam lima detik sejak waktu target.</sub></p>


Gunakan Overview untuk pembacaan live dan panel checkpoint bertanggal atau panel per jam untuk rekaman.
Nilai live bisa sah walaupun jendela pencatatan terjadwal sudah terlewat.

<a id="dashboard-pages"></a>

### Halaman dashboard dan pembacaan live

Gunakan AP perangkat saat konfigurasi awal. Jika perangkat sudah terhubung ke Wi-Fi, gunakan IP client
yang terlihat di halaman OLED **WI-FI / LORA**. Pilih **EN** atau **ID** di bagian atas.
[Konfigurasi awal](#first-startup)

| Halaman | Kegunaan |
| --- | --- |
| **Ringkasan** | Lihat angka dan riwayat. Mode listrik menampilkan energi kumulatif, arus jika didukung, serta daya atau faktor daya. Mode gas menampilkan dial, total, tekanan, suhu, dan konsumsi per jam. |
| **Koneksi meter** | Pilih mode dan setelan serial, scan alamat meter, atau buka diagnostik dan tangkapan mentah. |
| **Perangkat & arsip** | Periksa jam, Wi-Fi, OLED, LoRa, serta kondisi perangkat. Unduh arsip yang tersedia. |

Bagian atas menampilkan koneksi stasiun dan kondisi meter. Ringkasan menampilkan nilai register dan
memutar ulang request serta respons RS485 saat datanya tiba. Tanda pisah menunjukkan angka belum
tersedia.

Periksa umur sampel sebelum membandingkan nilai. Pada mode listrik, buka **Rincian meter** untuk melihat
register dan rasio. Tampilan kWh bergerak untuk angka yang diterima, dengan tiga desimal sesuai bahasa
pilihan. Jika angka belum tersedia, tampilannya berupa tanda pengganti.

Buka Perangkat & arsip → Koneksi Wi-Fi untuk melihat IP aktif. Buka Koneksi meter untuk pembacaan
mentah, scan, dan pengikatan perangkat tersimpan. Aktivitas RS485 menunjukkan lalu lintas yang teramati.
Untuk pengiriman ke website, ikuti prosedur build privat pada bab 7.

<a id="oled-and-user-button"></a>

### OLED, LED status, dan tombol USER

<p align="center"><img src="../assets/oled-pages.svg" alt="Simulasi layar pemuatan dan lima halaman OLED pada mode daya." width="920"></p>
<p align="center"><sub><b>Gambar 5.2</b> Layar mode daya yang representatif menampilkan pemuatan, data langsung, checkpoint, koneksi, dan diagnostik.</sub></p>

<p align="center"><img src="../assets/oled-screensaver.svg" alt="Simulasi frame animasi monokrom nomor 0, 250, dan 500." width="920"></p>
<p align="center"><sub><b>Gambar 5.3</b> Tiga frame representatif menampilkan animasi saat idle yang didekode dari data animasi firmware.</sub></p>


Tekan singkat **USER** untuk berpindah halaman. Pada mode listrik, halaman menampilkan energi,
checkpoint pagi, checkpoint sore, Wi-Fi/LoRa, dan diagnostik. Pada mode gas, dua halaman awal
menampilkan debit standar dan 24 batang konsumsi per jam.

Tahan USER sekitar satu detik pada halaman checkpoint listrik untuk berpindah slot. Pada halaman lain,
tindakan ini mengubah status senyap alarm. Jika layar sedang idle, tekanan pertama hanya membangunkan
layar dan membuka halaman awal. Atur waktu idle di **Perangkat & arsip**.

Halaman **WI-FI / LORA** menunjukkan IP AP dan station, serta apakah LoRa nonaktif, belum siap, menunggu
ACK terautentikasi, atau sudah dipasangkan. Ubah pengaturan koneksi dari dashboard di browser. LED
GPIO35 menyala saat jalur Wi-Fi AP atau station tersedia.

Saat boot, OLED menahan gambar pembuka selama tiga detik sebelum menampilkan progres. Wi-Fi dan
pembacaan meter tetap mulai saat OLED tidak terdeteksi. Layar 128 × 64 dan DS3231 memakai pengontrol I²C
yang berbeda. Gunakan `OLED_ROTATE_180` untuk memutar layar.
[Konfigurasi board](../../firmware/include/board.h)

Screensaver memiliki batas waktu bawaan 60 detik. Pilihan waktu adalah 10 hingga 3600 detik, dan nol
menonaktifkan animasi. Bitmap splash dirender dengan urutan LSB-first dari aset repositori. Lihat
[atribusi aset OLED](../../NOTICE).

<a id="clock"></a>

### Clock

<p align="center"><img src="../assets/clock-source.svg" alt="Pilihan waktu dari DS3231, SNTP yang masih segar, atau status waktu tidak tersedia." width="920"></p>
<p align="center"><sub><b>Gambar 5.4</b> DS3231 yang valid diprioritaskan sebelum waktu sementara dari SNTP yang masih segar, dengan perbaikan yang melindungi hari yang sudah tercatat.</sub></p>


Periksa waktu WIB sebelum mengandalkan pencatatan terjadwal. Browser menampilkan waktu dari acuan UTC
perangkat dan memperbarui acuan setiap lima menit, saat revisi jam, atau saat tersambung kembali.
**Sinkronkan RTC dari browser** harus dijalankan oleh operator. Gunakan browser dengan waktu yang benar
dan hindari jendela pengambilan data. [Waktu checkpoint](#what-the-device-saves)

Untuk pencatatan, stasiun mengutamakan DS3231. Sinkronisasi jaringan yang berumur kurang dari enam jam
menjadi sumber waktu aktif saat RTC tidak tersedia. NTP boleh memperbaiki satu kali per boot jika RTC
terdeteksi tetapi waktunya tidak sah dan koreksi lolos pemeriksaan tanggal yang dilindungi.

<a id="buzzer"></a>

### Buzzer

Gunakan **Senyapkan alarm** di **Perangkat & arsip** untuk membisukan suara. Status alarm tetap terlihat
di dashboard dan OLED. [Panduan OLED](#oled-and-user-button) menjelaskan cara memakai tombol USER.

**Bunyi saat perangkat menyala** di panel yang sama mengatur melodi singkat pada boot berikutnya dan
aktif secara bawaan. Alarm memakai dua nada yang berselang. Kontrol mute di dashboard dan tekan lama
USER tetap dapat membisukan alarm.

<a id="retrieve-scheduled-meter-readings"></a>

### Mengambil angka meter terjadwal

Di **Checkpoint kWh terjadwal**, periksa tanggal WIB, pilih shift, lalu unduh CSV. Buka riwayat untuk
memilih hari sebelumnya. Opsi selisih menambah kolom bila dua rekaman berurutan dapat dibandingkan.
Jadwal pagi berjalan setiap setengah jam dari 06.00 sampai 08.00, dan jadwal sore dari 17.00 sampai
19.00. [Aturan waktu dan penyimpanan](#what-the-device-saves)

Pada mode gas, pilih **24 jam** atau **48 jam** di **Konsumsi per jam**. Batang nol adalah hasil yang
sah. Celah berarti pasangan angka totalizer tidak dapat digunakan.
[Catatan gas per jam](#hourly-records-and-alarms)

<a id="what-the-device-saves"></a>

### Data yang disimpan

Checkpoint menyimpan angka kWh kumulatif dari profil meter yang dipilih pada jadwal tertentu. Jika 07.00
tercatat 128.400,000 kWh dan 07.30 tercatat 128.408,000 kWh, kedua angka asli tetap tersedia pukul
09.20. Selisih yang dapat ditampilkan adalah 8,000 kWh.

Saat checkpoint berlangsung, logger harus menyala, memiliki waktu valid, dan menerima pembacaan yang
sah. Hasil disimpan di flash Heltec. Pencatatan tetap berjalan saat router, HP, dan browser terputus.

<a id="daily-schedule"></a>

### Jadwal harian

Tanggal arsip serta jadwal memakai WIB, UTC+7. DS3231 menyimpan UTC.

| Pagi | Sore |
| --- | --- |
| 06.00 | 17.00 |
| 06.30 | 17.30 |
| 07.00 | 18.00 |
| 07.30 | 18.30 |
| 08.00 | 19.00 |

Jadwal berada pada `CAPTURE_MINUTES` di [checkpoint_log.h](../../firmware/include/checkpoint_log.h),
dengan schema terpisah dari sembilan interval lama. Rilis ini tidak mengubah batas interval hasil
interpolasi menjadi checkpoint mentah. Pencatatan baru dimulai ketika firmware baru berjalan, sehingga
waktu yang sudah terlewat sebelum pemasangan tidak dapat direkonstruksi.

<a id="collect-readings-after-the-scheduled-time"></a>

### Mengambil rekaman setelah jadwal lewat

1. Hubungkan HP ke **Midea Engineering-XXXXXXXXXXXX**, password **betahdijre12345**, lalu buka **http://192.168.4.1**. Alamat lokal client juga dapat dipakai pada mode client atau gabungan.
2. Buka **Ringkasan → Checkpoint kWh terjadwal** dan periksa tanggal rekamannya. Pilih Pagi atau Sore untuk melihat lima baris. Kolom angka meter berisi kWh kumulatif, sedangkan Dibaca pada menunjukkan waktu respons aktual dalam WIB.
3. Pilih **Unduh CSV checkpoint** untuk menyimpan hari yang ditampilkan. Untuk hari sebelumnya, buka **Rekaman checkpoint sebelumnya**, pilih tanggal lalu unduh CSV. Rentang retensi adalah hari tersimpan terbaru beserta hari-hari yang tersedia sebelumnya, sebanyak 31 hari kalender.
4. Aktifkan **Tampilkan selisih antar-checkpoint** jika membutuhkan konsumsi antar-rekaman. Tampilan awal tetap berupa angka meter asli. Pada OLED, tekan singkat USER untuk memilih halaman capture pagi atau sore dan tahan USER untuk berpindah di antara lima rekaman beserta tanggalnya.

Baris Tercatat tidak ditimpa lagi pada hari itu, dan menyimpan waktu aktual serta keterlambatan
pembacaan. Menunggu berarti checkpoint belum difinalisasi. Terlewat berarti tidak ada pembacaan sah
dalam jendela penerimaan. Badge penyimpanan mengacu pada hari rekaman, sehingga tanggal perlu
diperhatikan ketika penyimpanan sedang melaporkan backlog.

<a id="timing-and-admission"></a>

### Timing dan penerimaan

Akuisisi normal menargetkan dua detik. Dari dua detik sebelum checkpoint yang belum terisi sampai lima
detik setelahnya, task akuisisi memprioritaskan kWh dibanding pembacaan daya serta nilai pembanding, dan
menunda refresh rasio jika rasio yang ada masih valid. Retry checkpoint menargetkan 250 ms dengan tetap
mengikuti jarak request dan timeout terbatas pada transport bersama. Backoff handshake tidak menghalangi
pembacaan energi langsung pada periode prioritas tersebut.

Checkpoint menerima pembacaan sah pertama dengan bracket dari sumber waktu aktif (DS3231 atau NTP) yang
dimulai pada atau setelah jadwal, lalu selesai paling lambat lima detik sesudah jadwal. Urutan waktu
harus benar, rentang bracket maksimal dua detik serta durasi monotonic maksimal 2500 ms. Pencatat
memakai basis energi dari profil terpilih. PT dan CT tervalidasi diterapkan sekali pada counter
sekunder, sedangkan nilai kWh primer dari meter langsung dicatat. Nilai mentah dan faktor skala disimpan
bersama nilai kumulatif `double`.

Pembacaan DS3231 beresolusi satu detik dan meter memperbarui counternya secara internal. Label 07.00
tidak mengklaim sampling atomik tepat 07:00:00.000. Kedua timestamp bracket serta keterlambatan respons
disimpan agar observasi aktual terlihat. Checkpoint mentah tidak diinterpolasi, tidak diisi nol ketika
gagal, dan tidak diisi belakangan memakai angka di luar jendelanya.

Hilangnya atau berpindahnya sumber waktu, daya terputus, pembacaan tidak tersedia atau maintenance aktif
dapat membuat checkpoint terlewat. Sinkronisasi NTP berumur kurang dari enam jam dapat menyediakan waktu
yang valid saat DS3231 tidak tersedia. Dashboard melaporkan saat pencatatan memerlukan sumber waktu,
sementara pembacaan langsung dapat berlanjut. Data uji diagnostik tidak masuk rekaman produksi. Koreksi
jam tidak menimpa baris yang sudah tercatat maupun terlewat, dan tanggal yang mendahului rekaman
tersimpan ditolak.

<a id="differences-are-derived-data"></a>

### Selisih merupakan data turunan

Ada empat pasangan berurutan dalam setiap shift, sehingga tersedia delapan kemungkinan selisih sehari.
Tidak ada pengurangan dari 08.00 ke 17.00. Kedua endpoint harus tercatat, mempunyai metadata
meter/serial/rasio yang sama serta generasi pencatatan kontinu yang sama. Reboot, reset yang terdeteksi,
perubahan setting maupun gap sampel berlebih membuat selisih yang melintasi gangguan tidak tersedia
tanpa menghapus angka mentah.

Selisih yang sah mewakili perubahan di antara waktu pembacaan aktual, yang dapat sedikit berbeda dari
label jadwal. Selisih yang tidak tersedia dibiarkan kosong pada CSV dan ditampilkan sebagai tanda pisah
di UI. Sembilan interval lama tetap mempunyai aturan tersendiri dan dapat dibuka melalui
**Jadwal interval sebelumnya dan analisis** atau diekspor lewat `/api/export`.

<a id="checkpoint-api-and-csv"></a>

### API checkpoint dan CSV

`/api/status` membawa proyeksi `checkpoints` hari tersimpan terbaru. Endpoint baca
`/api/checkpoints?day=<day>` mengembalikan satu hari, dan tambahan `&format=csv` mengunduhnya.
`/api/history?kind=checkpoints` mencantumkan hari tersedia, termasuk record NVS saat filesystem gagal.
Endpoint history/export lama mempertahankan format intervalnya.

Kolom CSV meliputi tanggal, shift, jadwal WIB, waktu bracket aktual, keterlambatan respons, kWh
kumulatif, counter raw sekunder, PT numerator/denominator, CT, slave ID, baud/parity, status serta
selisih opsional dari checkpoint sebelumnya. Kolom kosong berarti data tidak tersedia, bukan nol. Nama
file diawali `fort-checkpoints-` agar mudah dibedakan dari CSV interval lama.

Schema 3 memakai baris 42 byte dan record harian 446 byte, dengan profil pada byte 38 serta ID meter
bernama pada byte 40 sampai 41. Schema 1/2 tetap dibaca dengan baris 40 byte dan ukuran 426 byte semula.
Capture lama mendapat ID nol. Ekspor CSV menambahkan `saved_meter_id` dan selisih tidak melintasi
pergantian inventory. Baca [Pencarian meter](#meter-discovery) untuk alokasi ID dan pemulihan registry.

<a id="gas-flow-operation"></a>

## 6. Flow meter turbin gas

<p align="center"><img src="../assets/gas-hourly-archive.svg" alt="Awal jam, jendela penerimaan lima detik, dan arsip gas 62 hari." width="920"></p>
<p align="center"><sub><b>Gambar 6.1</b> Pembacaan yang diterima tepat waktu pada awal jam masuk ke arsip LittleFS khusus yang diperiksa dengan CRC dan disimpan selama 62 hari.</sub></p>


<a id="select-and-read-the-meter"></a>

### Pilih dan baca meter

1. Sambungkan A dan B meter ke modul RS485 Rev.5. Cocokkan setelan serial dengan menu komunikasi meter. [Wiring Rev.5](#rev-5-wiring)
2. Buka **Koneksi meter → Mode meter** dan pilih **Flow meter turbin gas**. Isi ID, baud, serta interval polling. Atur skala dial dan simpan. Periksa **Aktif di perangkat** untuk memastikan setelan sudah diterapkan.
3. Bandingkan debit standar dan total dengan tampilan meter. Atur jenis tekanan dari menu meter. Untuk jalur LPG, atur densitas dan koreksi kompresibilitas sesuai LPG.

Unit tanpa mode tersimpan memulai dalam mode Meter listrik. Record mode versi 1 mempertahankan mode dan
skala sebelumnya serta memakai nilai awal berikut untuk pengaturan baru.

| Pengaturan | Nilai awal | Nilai yang diterima |
| --- | --- | --- |
| ID slave Modbus | 1 | 1 sampai 247 |
| Baud | 9600 | 1200, 2400, 4800, atau 9600 dengan 8N1 |
| Interval polling | 1.000 ms | 1.000 sampai 60.000 ms |
| Skala penuh gauge | 50 Nm³/h | 1 sampai 10.000.000 Nm³/h |
| Rollover totalizer | 100.000.000 Nm³ | 1 sampai 1.000.000.000 Nm³ |

Ringkasan menampilkan umur sampel di dekat debit standar dan dial. Total standar, debit aktual, tekanan
dalam kPa, dan suhu juga terlihat. Angka tetap tampil jika debit melampaui skala. Angka dan jarum hilang
jika sampel gagal atau kedaluwarsa. Nol tetap ditampilkan sebagai pembacaan. Opsi reduced motion
meniadakan animasi jarum.

Saat menetapkan kondisi acuan, periksa skala penuh dial dan angka pembacaan ketika meter beroperasi.
Naikkan skala penuh bila rentang dial perlu diubah. Pengaturan skala hanya memengaruhi dial, sedangkan
modulus totalizer yang tersimpan mengatur penanganan rollover.

<a id="gas-profile-and-sample-quality"></a>

### Profil gas dan mutu sampel

Transport FC03 baca-saja yang dipakai bersama memvalidasi respons meter turbin sebelum mengurai debit,
tekanan, suhu, dan totalizer. Lihat [peta register meter gas](REFERENCE.md#gas-flow-meter-register-map)
untuk urutan word, alamat, satuan, kondisi standar, serta rumus penyusunan totalizer.
[Kontrak data lapangan](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/docs/DATA_CONTRACT.md)
dan
[fixture dari respons yang ditangkap](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/tests/field_frames.hpp)
mendokumentasikan pengamatan yang mendasari peta tersebut.

Totalizer yang sah bisa tetap tersedia saat salah satu pembacaan lain kosong. Nilai non-finite dan
tekanan atau debit negatif dibiarkan kosong di dashboard, tidak dipakai untuk alarm ambang, dan tidak
disertakan dalam HTTPS. Suhu negatif yang finite tetap diterima. Batas tunggu respons adalah 450 ms.
Setelah tiga kegagalan, stasiun memberi jeda sedikitnya lima detik antarpercobaan. Sampel live lokal
kedaluwarsa setelah 3,5 detik. Karena itu, interval polling yang lebih panjang dapat menyisakan jeda
tanpa nilai meski komunikasi masih sehat.

<a id="hourly-records-and-alarms"></a>

### Catatan per jam dan alarm

DS3231 menyimpan UTC dan menjadi sumber waktu saat valid. Sinkronisasi NTP yang masih berlaku dapat
menyediakan UTC saat RTC tidak tersedia. Mode flow memulai request baru pada setiap pergantian jam dan
mencatat hasil jika diterima dalam dua detik sejak request dan lima detik sejak pergantian jam.
Pembacaan yang gagal tepat di pergantian jam dicoba ulang setelah 500 ms selama jendela lima detik masih
terbuka. Jam yang tidak valid, jendela pembacaan yang terputus, atau tidak adanya pembacaan valid di
dalam jendela akan menghasilkan celah. LittleFS mempertahankan arsip bergilir 62 hari berisi catatan
tetap dengan CRC dan pemulihan staging setelah listrik padam. Dashboard menampilkan konsumsi 24 atau 48
jam dan OLED menampilkan 24 batang per jam, dengan label waktu WIB.

Konsumsi satu jam adalah selisih antara total saat jam dimulai dan total saat jam berikutnya dimulai.
Jika total dalam rentang yang dikonfigurasi turun dari lebih dari 90% modulus ke kurang dari 10%, volume
yang tersisa sebelum rollover dijumlahkan dengan total baru. Jam dibiarkan kosong jika salah satu
catatan hilang atau terjadi penurunan lain.

Jika filesystem sedang sibuk saat arsip ditulis, logger mencoba kembali menyimpan catatan tersebut meski
mode sudah berganti menjadi Power. Catatan yang masih menunggu di RAM dapat hilang sebelum tahap
penyimpanan ke flash terverifikasi. Pencatatan memerlukan DS3231 yang valid atau sinkronisasi NTP
berumur kurang dari enam jam. Dashboard melaporkan saat sumber waktu tidak tersedia, sementara pembacaan
langsung masih dapat tampil.

Jika modulus diubah, gunakan nilai yang sama di dashboard dan pada pengaturan deployment situs
`IOT_GAS_ROLLOVER_NM3` agar hasil konsumsi per jam sama. Pengaturan situs berlaku untuk seluruh
deployment.

Aktifkan alarm tekanan rendah, tekanan tinggi, debit standar tinggi, atau kehilangan koneksi di
**Mode meter → Alarm flow**. Semua berawal dari kondisi nonaktif. Alarm ambang memakai histeresis yang
bisa diatur dan memerlukan tiga sampel berturut-turut untuk aktif atau pulih secara bawaan. Alarm
koneksi aktif setelah sepuluh detik tanpa sampel sah secara bawaan. Alarm pulih saat jumlah sampel baru
yang disetel tercapai.

Alarm aktif tampil di OLED dan dashboard. Perubahannya juga dicatat di log serial. Tahan USER pada mode
Flow atau gunakan kontrol mute untuk membisukan suara sambil tetap menampilkan alarm.

<a id="gas-delivery-and-trends"></a>

### Pengiriman gas, tayangan live, dan tren

Jika konfirmasi HTTPS terakhir yang terverifikasi lebih tua dari ring 62 hari, jam di antaranya sudah
tidak ada di stasiun. Pengunggah melaporkan `gas_archive_window_exceeded` dan melanjutkan dari jam
tertua yang masih tersimpan sehingga pengiriman berlanjut dan tidak macet. Adaptive-LoRa mengikuti
aturan yang sama. Ekspor atau unggah catatan sebelum stasiun offline lebih dari 61 hari.

Worker HTTPS yang sama memerlukan sumber terdaftar sebagai `gas-turbine` untuk mode Flow. Profil yang
berbeda memblokir pengiriman dan ditampilkan pada status IoT. Catatan per jam masuk antrean setelah
penyimpanan flash terverifikasi dan dikonfirmasi lewat ID UTC, misalnya `gas_20261201T05Z`. Salinan
lokal tetap tersedia. Pengiriman catatan per jam, yang menyimpan kursor konfirmasi ke flash, ditahan
mulai 15 detik sebelum setiap pergantian jam sampai 20 detik sesudahnya. Pengiriman live tetap berjalan
pada periode itu. Worker mengirim heartbeat setiap 15 detik secara bawaan dan mengikuti interval server
antara 10 sampai 60 detik. Pengguna yang sedang melihat data di situs membuka jendela pengiriman
singkat. Selama jendela itu worker mengirim pembacaan segar pada interval yang diminta, 1 sampai 10
detik dengan nilai umum dua detik. Respons pembatasan laju pada heartbeat, unggahan live, atau unggahan
per jam menghentikan pengiriman live hingga ada konfirmasi terautentikasi berikutnya. Pengiriman live
menyertakan alarm aktif jika ada sampel segar.

Setiap heartbeat yang diterima membandingkan sumber waktu aktif dengan `server_time` dari situs.
`/api/status` melaporkan selisihnya sebagai `iot.clockSkewSeconds` (null sebelum heartbeat pertama
diterima). Jendela live diukur dengan jam situs, sehingga selisih RTC beberapa detik tidak memotongnya.
Jika selisih lebih dari 10 detik, dashboard menampilkan peringatan. Gunakan
**Sinkronkan RTC dari browser** pada komputer dengan jam yang benar. NTP hanya dapat memperbaiki RTC
yang terdeteksi tetapi tidak valid. Percobaan dilakukan sekali per boot dengan perlindungan hari
rekaman.

Tren mencatat satu pembacaan untuk setiap slot UTC lima menitan, meskipun kartu gas tidak dibuka.
Titik sebuah slot adalah sampel segar dan valid pertama yang diambil dalam 120 detik pertama slot itu,
dan titik tersebut memerlukan volume standar kumulatif serta laju aliran standar. Stasiun menyimpan
setiap titik ke ring flash 14 hari begitu titik diambil, sehingga gangguan Wi-Fi, TLS, atau website tidak
lagi meninggalkan celah pada grafik. Titik yang belum dikonfirmasi website dikirim ulang kemudian dengan
isi dan event ID `gast_` yang sama, lalu website menghapus duplikatnya. Worker memprioritaskan heartbeat
yang jatuh tempo, disusul titik tren terbaru dan sampel live. Setelah itu giliran rekaman tersimpan. Jika
antrean tren dan rekaman per jam sama-sama menunggu, keduanya dikirim bergantian sehingga rekaman per jam
mendapat paling sedikit setiap giliran kedua. Setelah tiga sampel live berturut-turut, satu rekaman
tersimpan didahulukan. Pengambilan titik tren tidak bergantung pada status pengiriman: penolakan heartbeat
atau gangguan website hanya menunda pengiriman, sedangkan deret lima menitan di stasiun tetap lengkap.

Titik tersimpan baru dilepas setelah website menerimanya, mengembalikan tanda terima duplikat, atau
menolak titik itu secara permanen (`EVENT_CONFLICT`, `TREND_EXPIRED`, atau event tidak valid). Batas
laju, kegagalan autentikasi, redirect, dan tabel tren yang belum tersedia mempertahankan semua titik
untuk percobaan berikutnya. Setelah lima penolakan berturut-turut tanpa satu pun titik yang diterima,
stasiun mempertahankan titik yang tersisa dan mencoba lagi setelah jeda tren biasa, yang bertambah hingga
paling lama lima menit, karena penolakan beruntun
menunjuk ke masalah di website, bukan pada rekamannya. Saat ring penuh, titik pertama pada hari UTC baru menggantikan hari yang
disimpan 14 hari sebelumnya, dan titik yang lebih tua dari 14 hari tidak pernah dikirim ulang. Penulisan
capture dan record pelepasan dilakukan di luar jeda batas jam. Website menyimpan riwayat tren selama 14
hari dengan migrasi 014. Worker menawarkan setiap sampel live sekali serta memeriksa batas umur lima
detik dan masa berlaku sesi live sebelum memulai HTTPS.

`/api/status` menampilkan `iot.trendSent` untuk slot yang dikonfirmasi sejak boot, termasuk yang dikirim
ulang, dan `iot.trendDropped` untuk titik yang dibuang sejak boot: titik yang tidak tersimpan dan tidak
dikonfirmasi sebelum titik berikutnya, atau titik yang ditolak website secara permanen.
`iot.lastTrendUTC` berisi detik Unix UTC terjadwal dari slot terakhir yang dikonfirmasi, atau nol sebelum
konfirmasi pertama. `iot.trendQueued` menghitung titik tersimpan yang masih menunggu konfirmasi dan
`iot.trendBacklogOldestUTC` adalah slot titik terlama yang masih akan dikirim, atau nol.
`iot.trendBacklogDropped` menghitung titik yang belum dikonfirmasi tetapi hilang karena ring tertimpa
atau melewati batas 14 hari sejak boot, dan `iot.trendResent` menghitung titik antrean yang dikonfirmasi
setelah dikirim ulang sejak boot.

<a id="provision-a-website-node"></a>

#### Daftarkan node ke situs

Siapkan deployment dan daftarkan sumber gas melalui
[Provisi stasiun flow meter gas](#provision-a-gas-flow-meter-station). Simpan mode gas dan bandingkan
debit standar serta totalizer sebelum mengonfirmasi pengiriman. Lakukan build privat dengan header
website yang sesuai.

Setelah transaksi aktif selesai, penyimpanan perubahan mode memindahkan UART1 ke reader yang dipilih dan
menghapus pembacaan langsung sebelumnya. Checkpoint, arsip, dan frame LoRa listrik tetap memakai satuan
dan format listrik. Arsip listrik yang selesai tetap tersedia di **Perangkat & arsip**. Jika record mode
tersimpan tidak dapat dipulihkan, simpan mode secara eksplisit untuk melanjutkan pembacaan.

`/api/status` mempertahankan field `meterSource` dan `gas.sample` yang sudah ada. Status menambah
`meterSource.flow` untuk pengaturan tersimpan dan memberi `gas.alarms`, `gas.archiveReady`, serta
`gas.hourly` dalam mode Flow. Objek riwayat memuat waktu akhir UTC dan 48 nilai konsumsi berurutan dalam
Nm³. Nilai yang hilang dikirim sebagai null. POST terautentikasi ke `/api/meter-source` mengantrekan
penyimpanan. HTTP 202 mengonfirmasi penerimaan perintah, dan hasil perintah mengonfirmasi penyimpanan
terverifikasi.

<a id="networking"></a>

## 7. Jaringan dan koneksi ke website

<p align="center"><img src="../assets/network-modes.svg" alt="Mode AP, mode klien dengan AP pemulihan, dan mode ganda." width="920"></p>
<p align="center"><sub><b>Gambar 7.1</b> Dasbor yang sama dapat diakses melalui antarmuka AP dan klien yang aktif sesuai mode tersimpan.</sub></p>


<a id="reach-the-application"></a>

### Membuka aplikasi dan memilih Wi-Fi

Di **Perangkat & arsip → Koneksi Wi-Fi**, pilih mode dan jaringan 2,4 GHz atau isi nama SSID persis di
kolom manual. Untuk jaringan Personal, gunakan 8 sampai 63 karakter ASCII tercetak atau kunci WPA heksadesimal
64 digit. Kolom kosong memakai ulang kata sandi hanya untuk SSID yang sama. Pilih opsi jaringan terbuka
jika diperlukan. Periksa **Hasil koneksi** setelah menyimpan.

| Mode | Alamat untuk membuka dashboard |
| --- | --- |
| Access point saja | Gunakan AP perangkat. Kredensial client tetap tersimpan. |
| Client dengan pemulihan AP | Gunakan AP saat percobaan koneksi, lalu alamat DHCP setelah masa tenggang AP 15 detik. |
| Access point + client | Gunakan salah satu antarmuka. Kanal AP mengikuti router. |

Firmware menunggu delapan detik setelah penyimpanan berhasil sebelum menerapkan mode. Setelan aktif
tetap dipakai jika penyimpanan gagal. Jika koneksi client gagal atau terputus, AP pemulihan kembali
tersedia. Jeda percobaan otomatis mulai dari sekitar 30 detik untuk jaringan Personal atau terbuka dan
60 detik untuk PEAP. Jeda bertambah saat kegagalan berulang hingga maksimal lima menit. Penolakan login
PEAP atau perubahan sertifikat server dapat memerlukan tindakan operator. Dashboard menggunakan HTTP
lokal dan token perubahan per boot. Gunakan LAN tepercaya yang mengizinkan akses antarklien.

AP mulai pada kanal 6 dan mendukung empat perangkat terhubung. Secara bawaan, setiap unit memiliki SSID
berbeda dan memakai kata sandi penyiapan yang sama. Batasi akses fisik ke perangkat selama konfigurasi.
Jika perangkat kelima gagal bergabung, putuskan salah satu dari empat perangkat lalu coba lagi.
Dashboard yang sudah terhubung dapat menampilkan pembacaan lama sementara ketika perangkat merespons
dengan HTTP 503 karena memori menipis. Dashboard akan meminta data kembali secara otomatis.

Pada mode gabungan, AP dan client berbagi satu radio. Saat client terhubung ke router, kanal AP dapat
berpindah mengikuti kanal router. Jika ponsel gagal mengikuti perpindahan kanal, sambungkan kembali ke
SSID perangkat dan buka dashboard di alamat AP pada OLED. Jika subnet router bertabrakan dengan subnet
AP yang dikonfigurasi, periksa alamat AP terbaru pada OLED. Pada mode client atau gabungan, membuka
**Perangkat & arsip** tanpa hasil pemindaian terbaru atau memilih **Pindai lagi** dapat mengganggu lalu
lintas sesaat ketika radio memindai kanal lain. Gunakan halaman **Ringkasan** untuk pemantauan rutin.

AP menyediakan akses lokal. Jika ponsel memberi peringatan bahwa jaringan tidak memiliki internet, pilih
untuk tetap terhubung (pada iPhone atau iPad, pilih **Without Internet** jika opsi itu muncul), lalu
masukkan alamat AP yang ditampilkan langsung di browser. Perangkat tidak mencegat pemeriksaan
konektivitas sistem operasi.

<a id="network-selection-custom-ip-and-oled"></a>

### Memilih jaringan, IP khusus dan OLED

<p align="center"><img src="../assets/oled-network.svg" alt="Simulasi layar koneksi OLED dalam mode AP, klien, dan ganda." width="920"></p>
<p align="center"><sub><b>Gambar 7.2</b> Tampilan OLED representatif menunjukkan alamat AP dan stasiun bersama status LoRa wire v1.</sub></p>


**Pindai lagi** memperbarui daftar jaringan. Pemindaian otomatis berjalan jika cache kosong atau lebih
lama dari 30 detik, dengan paling banyak 16 jaringan terlihat. Masukkan SSID tersembunyi secara manual.
Label hasil scan mengikuti informasi yang diumumkan jaringan. Gunakan mode keamanan dari IT.

Alamat AP khusus menerima alamat host IPv4 privat dengan subnet /24. Sambungkan ulang HP setelah
menyimpannya. Jika subnet bertabrakan dengan router, firmware mencoba alamat cadangan. Panel menunjukkan
alamat pilihan dan alamat AP aktif. Jika alamat lama gagal dibuka, lihat alamat aktif di
[halaman jaringan OLED](#oled-and-user-button).

<a id="scan-progress-and-recovery"></a>

### Progres scan dan pemulihan

<p align="center"><img src="../assets/network-attempt-states.svg" alt="Tahap koneksi Wi-Fi dan opsi pemulihan AP setelah kegagalan." width="920"></p>
<p align="center"><sub><b>Gambar 7.3</b> Stasiun siap setelah menerima GOT_IP baru seusai persiapan, autentikasi, dan perolehan alamat.</sub></p>


Koneksi client yang sudah aktif tetap dipertahankan. Scanner mengizinkan tiga percobaan dengan jeda 750
ms, batas radio 12 detik, dan batas keseluruhan 20 detik. Radio memakai 100 sampai 200 ms per kanal dan kembali
ke kanal utama selama 50 ms. Akuisisi tetap di core 1. Scanner menunggu 300 ms setelah antarmuka station
diaktifkan dan menahan asosiasi yang belum selesai sampai scan berakhir.

| Hasil | Arti |
| --- | --- |
| `radio_start` | Driver menolak mulai. |
| `radio_failed` | Driver melaporkan kegagalan saat selesai. |
| `radio_timeout` | Waktu scan radio habis. |
| `radio_enable` | Antarmuka station gagal diaktifkan. |

Scan yang selesai bisa menghasilkan daftar kosong. Jika HTTP terputus, browser membaca ulang generasi
scan yang sama dan mempertahankan daftar terakhir. Salin alasan serta kode driver ke chat bantuan. Dari
**Arduino IDE Serial Monitor pada 115200 baud**, salin baris **OUTPUT** yang diawali `[WiFi scan]`.

<a id="enterprise-wifi"></a>

### Pengaturan Wi-Fi Enterprise

Pilih Enterprise untuk SSID WPA2-Enterprise apa pun yang memakai PEAP/MSCHAPv2, misalnya `CorpWiFi`.
Gunakan AP stasiun untuk menambah atau mengubah kredensial dan ikuti [langkah koneksi PEAP](#peap-connection-steps).

Gunakan pemindaian Wi-Fi di dashboard untuk memeriksa jaringan sebelum provisi. Untuk memindai SSID
tersimpan secara terperinci, buka **Arduino IDE Serial Monitor** pada **115200 baud** dengan
**New Line**. Ketik `wifi-scan-ssid` di kolom **INPUT** lalu tekan
**Enter/Send**. Ulangi setelah setiap pemindaian selesai dengan jeda minimal dua detik. Salin baris
**OUTPUT** `[WiFi bench]` ke chat bantuan. Laporan mencantumkan rentang kanal radio serta setiap BSSID
yang cocok dengan kanal, RSSI, kode autentikasi dan cipher pairwise ESP-IDF, dan flag PMF yang
diumumkan AP. Nilai flag PMF `-1` berarti pengumumannya tidak tersedia. Tunda penyiapan Enterprise
jika SSID tidak terlihat dalam tiga pemindaian yang selesai di lokasi pemasangan.

<a id="peap-connection-steps"></a>

### Menyambung dengan PEAP

1. Masuk ke AP lokal Energy Station. Buka **Perangkat & arsip → Wi-Fi**, lalu pilih **Client + AP recovery** atau **AP + client**.
2. Pindai atau masukkan SSID, pilih **Enterprise**, lalu isi username dan password. Jika IT memberi nama DNS RADIUS, isi nama tersebut. Jika tidak, gunakan opsi percaya sertifikat server pertama di bawah, yang tidak memerlukan file CA. Gunakan outer identity otomatis kecuali IT memberi nilai tersendiri. Unggah CA privat tetap tersedia di pengaturan lanjutan.
3. Periksa jam perangkat sebelum menghubungkan station. Pemeriksaan masa berlaku sertifikat membutuhkan DS3231 yang valid atau sinkronisasi NTP yang masih berlaku. Simpan dan tunggu delapan detik untuk pergantian koneksi. Panel menampilkan tahapan autentikasi dan DHCP. Lihat IP aktif pada halaman OLED **WI-FI / LORA**.
4. Status online membutuhkan event GOT_IP baru yang cocok. Periksa lease dan akses dashboard dari IP baru, lalu ulangi setelah router terputus. Ikuti [validasi](VALIDATION.md) untuk penerimaan hardware.

<a id="enterprise-connection-and-storage"></a>

### Trust Enterprise dan penyimpanan kredensial

<p align="center"><img src="../assets/enterprise-wifi.svg" alt="Pilihan verifikasi server dan pertukaran PEAP melalui AP dan server RADIUS." width="920"></p>
<p align="center"><sub><b>Gambar 7.4</b> Stasiun memakai PEAP dan memeriksa kepercayaan server yang dikonfigurasi sebelum autentikasi tahap dalam.</sub></p>


Heltec memakai PEAP dengan EAP-MSCHAPv2 dan memeriksa rantai sertifikat RADIUS, masa berlaku, penggunaan
kunci, serta nama DNS server yang dikonfigurasi. SDK memakai bundle CA publik secara bawaan. Untuk PKI
privat, sediakan CA dalam format PEM. Ukur sisa RAM internal Heltec saat handshake.

Kredensial baru hanya dikirim lewat AP lokal yang dilindungi. Login tersimpan yang tidak berubah dapat
dicoba ulang dari kedua antarmuka lokal. Status HTTP tidak mengembalikan kredensial. AP bawaan memakai
WPA2 dan NVS standar menyimpan kredensial tanpa enkripsi.

Untuk login baru berbasis CA, gunakan nama server dari tim TI. SDK ESP-IDF 5.5.5 yang dipatok
menyediakan trust bundle CA publik lengkap.

<a id="trust-the-first-server-certificate"></a>

### Mempercayai sertifikat server pertama

Bundle CA publik adalah pilihan bawaan. Jika CA kantor atau nama server tidak tersedia, buka AP yang
dilindungi, pilih SSID Enterprise, lalu centang **Percayai sertifikat server pertama**. Masukkan nama
pengguna dan kata sandi PEAP, lalu simpan. Nama server boleh dikosongkan atau diisi dengan nama yang
dikonfirmasi oleh IT. Lakukan pendaftaran di jaringan yang dikenal karena koneksi pertama mempercayai
server yang dijangkau tanpa CA independen. Outer identity tetap dapat diatur.

Firmware mencatat sidik jari SHA-256 sertifikat server yang dipakai saat autentikasi, common name
subjek, dan penerbit untuk SSID tersebut. Koneksi berikutnya membutuhkan sertifikat yang sama, termasuk
setelah perangkat dinyalakan ulang. Supplicant ESP-IDF 5.5.5 memasang pemeriksa TLS khusus EAP sebelum
autentikasi bagian dalam. Masa berlaku, key usage, dan nama server yang diisi tetap diperiksa.

Jika panel menampilkan **Sertifikat server berubah**, hubungkan browser kembali lewat AP pemulihan.
Cocokkan sidik jari pengganti dengan yang diberikan IT. Konfirmasi pemeriksaan itu, lalu pilih
**Setujui sertifikat pengganti**. Perangkat memverifikasi sidik jari yang tersimpan di flash sebelum
mencoba lagi. Rotasi sertifikat atau server RADIUS lain dengan sertifikat berbeda juga memicu
pemeriksaan ini.

SNTP dimulai setelah station mendapat lease. Pada boot ketika RTC gagal dan belum ada sinkronisasi, PEAP
memerlukan jam yang valid sebelum terhubung. Gunakan jaringan Personal atau hotspot dengan internet
untuk mendapatkan sinkronisasi NTP awal, lalu pindah ke Enterprise.

Stasiun memverifikasi sertifikat leaf pertama yang terautentikasi di NVS sebelum menyatakan koneksi
online. Perubahan leaf ditolak sebelum autentikasi bagian dalam.

<a id="station-to-website"></a>

### Menghubungkan stasiun ke website

<p align="center"><img src="../assets/iot-uplink.svg" alt="Alur heartbeat, data gas langsung, dan arsip melalui worker HTTPS hingga konfirmasi." width="920"></p>
<p align="center"><sub><b>Gambar 7.5</b> Satu worker HTTPS menangani heartbeat, data gas langsung dengan izin sementara, dan pengiriman arsip dengan kursor persisten terpisah.</sub></p>


Pastikan meter berfungsi secara lokal sebelum mendaftarkan sumber website. Bagian berikut membahas
identitas, syarat deployment, build privat, dan verifikasi. Kontrak penerima dijelaskan dalam
`docs/iot.md` pada repositori website.

<a id="three-kinds-of-identity"></a>

### Tiga jenis identitas

Satu stasiun membawa tiga identitas yang saling terpisah. Tertukarnya identitas ini adalah penyebab
paling umum unggahan ditolak, jadi tentukan ketiganya sebelum mendaftarkan apa pun.

| Identitas | Tempat mengatur | Format | Fungsi |
| --- | --- | --- | --- |
| Sumber website: `device_id`, `meter_id`, `meter_profile` | Dialog **Add meter** di website, lalu dikompilasi ke firmware dari header yang diunduh | 1 sampai 64 karakter `A-Z a-z 0-9 _ -`, diawali huruf atau angka | Mengautentikasi unggahan HTTPS dan mengikatnya ke satu meter dan satu profil. Tidak dapat diubah setelah registrasi. |
| Device ID perangkat keras | Diturunkan firmware dari MAC pabrik | 12 karakter heksadesimal, misalnya `A1B2C3D4E5F6` | Nama AP dan hostname unik, `energy-a1b2c3d4e5f6`. Tidak pernah dikirim ke website sebagai `device_id`. |
| ID radio LoRa: network, node, gateway | Pengaturan LoRa di dashboard lokal | Angka 16 bit. Gateway bawaan `1`, node bawaan `2` | Mengalamatkan frame radio. Tidak berhubungan dengan ID website. |

Nama kartu di website (`display_name`, maksimal 80 karakter) adalah label keempat yang hanya bersifat
tampilan. Nama ini bisa diganti kapan saja tanpa menyentuh firmware.

<a id="choose-names-before-registering"></a>

### Tentukan nama sebelum registrasi

`device_id`, `meter_id` dan `meter_profile` tidak dapat diedit setelah registrasi. Nama yang salah
berarti sumber harus diarsipkan lalu didaftarkan ulang, dan riwayat lama tetap berada di ID lama.
Gunakan pola yang tetap masuk akal ketika jumlah perangkat bertambah.

| Kolom | Pola yang disarankan | Contoh |
| --- | --- | --- |
| `device_id` | `<pabrik>-<area>-<jenis>-<nn>` dengan huruf kecil | `uniland-a-gas-01`, `jre-mdp1-pwr-03` |
| `meter_id` | Model meter dan slave ID Modbus | `pm5110-s1`, `turbine-s1` |
| `meter_profile` | Persis sama dengan kunci profil di firmware | `schneider-pm5100-dr`, `gas-turbine` |
| Nama kartu | Teks bebas untuk operator | `UNILAND Gedung A inlet gas` |

Jangan pernah memakai ulang `device_id` untuk stasiun fisik lain, meskipun sumber lama sudah diarsipkan.
Website mengenali sebuah event dari `device_id` ditambah `event_id`, sehingga ID yang dipakai ulang
dapat bertabrakan dengan event lama yang tidak dapat diubah dan menghasilkan `EVENT_CONFLICT`.

Stasiun yang sudah menyimpan rekaman dapat didaftarkan ulang, misalnya setelah kunci profil berubah.
Posisi upload tetap dipakai. Rekaman yang sudah terkirim lewat HTTPS ke kartu lama tetap berada di sana
dan tidak dikirim lagi, sedangkan rekaman tersimpan setelah posisi tersebut masuk ke kartu baru. Sebelum
mem-flash header baru, tunggu sampai `iot.lastAckDay` dan `iot.lastAckSlot` di `/api/status` menunjukkan
rekaman terbaru. Hal ini penting dalam dua keadaan. Jika kunci profil berubah, rekaman profil lama yang
masih menunggu tidak dapat masuk ke kartu baru dan tetap tersimpan di stasiun. Jika stasiun dipindahkan
ke meter lain, rekaman meter lama yang masih menunggu akan muncul di kartu baru. Kartu yang menggantikan
kartu yang sudah dihapus, atau kartu di website lain, tidak menerima kembali rekaman yang lebih lama.
Hal ini juga berlaku jika stasiun beralih ke LoRa dan Gateway-nya mengunggah ke website lain.

Kunci profil harus sama dengan mode meter yang tersimpan di stasiun. Firmware mengenali kunci berikut
untuk sumber baru.

| Meter | Kunci profil |
| --- | --- |
| Fort | `fort` |
| Habuer | `habuer` |
| Acrel ADL400 | `acrel-adl400` |
| Acrel ACR10R-DxxTE | `acrel-acr` |
| Acrel APM800/801/810 | `acrel-apm` |
| Schneider PM5110, kWh Delivered + Received | `schneider-pm5100-dr` |
| Flow meter turbin gas | `gas-turbine` |

`schneider-pm5100` dan `adl400-legacy` hanya menjaga data arsip tetap terbaca. Jangan mendaftarkan
sumber baru dengan kunci tersebut.

<a id="one-station-one-binding"></a>

### Satu stasiun, satu binding

Satu stasiun mengompilasi tepat satu binding website. Jika mode meter atau profil power yang tersimpan
berbeda dari `meter_profile` yang dikompilasi, uploader melaporkan `active_meter_profile_mismatch` dan
hanya mengirim heartbeat. Kartu di website tetap **Connected** tetapi tidak menerima pembacaan. Ini
mencegah data power masuk ke sumber gas atau sebaliknya. Dashboard menyebutkan mode yang harus dipilih. Untuk
memindahkan board dari power ke gas, daftarkan sumber kedua dengan `gas-turbine`, unduh headernya, build
dan flash ulang image, lalu simpan **Gas turbine flow meter** pada **Meter mode**. Arsip power di board
tetap utuh.

<a id="prepare-the-website-deployment"></a>

### Siapkan deployment website

Stasiun dapat mengirim catatan ke endpoint website HTTPS mana pun yang dapat dijangkau dan menerapkan
API ingest IoT. Operator website menyelesaikan langkah ini satu kali per deployment. Periksa setiap
butir sebelum memprovisi stasiun pertama, karena stasiun tidak dapat membedakan migrasi database yang
belum diterapkan dari jaringan yang bermasalah.

1. Untuk website proyek ini, isi `APP_ORIGIN` dan `IOT_PUBLIC_ORIGIN` dengan origin HTTPS yang persis, tanpa path atau garis miring di akhir. Endpoint ingest memakai tambahan `/api/iot-ingest`, seperti `https://server.example/api/iot-ingest`.
2. `IOT_ENABLED=1`. Sumber gas juga memerlukan `IOT_GAS_ENABLED=1` dan migrasi `013_iot_gas_live.sql`. Tombol **Read now** untuk sumber power memerlukan `IOT_MANUAL_REFRESH_ENABLED=1` dan migrasi `010`. Stasiun membandingkan waktu permintaan dengan jamnya sendiri yang sudah dikoreksi memakai selisih waktu website dari heartbeat terakhir, sehingga jam yang tertinggal beberapa detik tetap melayani permintaan.
3. Stasiun harus dapat menjangkau endpoint tanpa login interaktif. Lapisan proteksi deployment dapat mengembalikan HTTP 401 sebelum permintaan mencapai API ingest. Firmware melaporkannya sebagai `heartbeat_401_upstream_protection`.
4. Gunakan URL ingest akhir karena firmware tidak mengikuti pengalihan. Secara bawaan, firmware memakai bundle CA publik ESP-IDF. Untuk endpoint LAN dengan sertifikat yang diterbitkan oleh CA internal, [pasang CA root berumur panjang lewat USB](#private-website-endpoint).

<a id="private-station-build"></a>

### Menyiapkan build privat untuk stasiun

1. Di halaman Perangkat IoT admin situs, daftarkan meter yang terpasang dan pilih profil yang sama dengan dashboard lokal. Meter gas juga memerlukan fitur gas dan migrasi situs. [Pendaftaran gas](#provision-a-website-node)
2. Unduh `iot_credentials.local.h` milik perangkat dan simpan tanpa perubahan di `firmware/include/`. Build `heltec_v3` untuk perangkat tersebut. Jaga kerahasiaan header dan image hasil build. Paket publik tidak memuat header dan mencatat data secara lokal.
3. Sambungkan station ke Wi-Fi. Pastikan situs menerima heartbeat terautentikasi dan pembacaan untuk profil yang dipilih.

<a id="provision-a-power-meter-station"></a>

### Provisi stasiun power meter

1. Di dashboard lokal stasiun, buka **Meter setup**, pilih meter yang terpasang lalu simpan. Bandingkan kWh live dengan layar meter sebelum melanjutkan. Stasiun yang membaca register salah akan mengunggah angka yang salah dengan tanda tangan yang valid.
2. Di website, buka **Smart Meter Reading**, pilih **Add meter**, pilih pabrik dan kunci profil dari tabel di atas, lalu isi `device_id` dan `meter_id`.
3. Unduh header privat `iot_credentials.local.h` selagi dialog masih menampilkan kunci. Kunci hanya ditampilkan satu kali. Jika hilang, gunakan **Replace key** lalu unduh header baru.
4. Salin header tanpa diubah ke `firmware/include/iot_credentials.local.h`. Git mengabaikan file ini. Jangan menempelkan kunci ke chat, screenshot, pesan commit atau issue tracker.
5. Build dan flash image `heltec_v3` dari direktori `firmware` sesuai [panduan flashing](#compatible-target). Header ikut dikompilasi, sehingga setiap stasiun memerlukan build sendiri.
6. Hubungkan stasiun ke Wi-Fi melalui pengaturan jaringan di dashboard lokal dan pastikan jam valid. TLS memerlukan waktu yang benar.
7. Buka `/api/status` atau panel status dashboard dan tunggu sampai `iot.error` bernilai `heartbeat_accepted`. Kartu di website berubah menjadi **Connected** dalam satu heartbeat, biasanya 60 detik.
8. Tunggu checkpoint berikutnya pada 06:00, 06:30, 07:00, 07:30, 08:00, 17:00, 17:30, 18:00, 18:30 atau 19:00 WIB, atau pembacaan live sepuluh menitan. Bandingkan nilai di website dengan layar meter.

<a id="private-website-endpoint"></a>

### Endpoint website privat lewat USB

Stasiun dapat beralih ke endpoint HTTPS di LAN tanpa build ulang. Gunakan header provisi privat
yang sama jika server tujuan memiliki registrasi perangkat yang sama. Sambungkan lewat USB dan buka
**Arduino IDE Serial Monitor** pada **115200 baud** dengan **New Line**. Masukkan setiap perintah
atau jawaban di bawah ke kolom **INPUT**, lalu tekan **Enter/Send**.

1. Masukkan `website-endpoint`. Saat diminta, masukkan URL ingest lengkap, misalnya `https://192.0.2.10:8443/api/iot-ingest`. Jika URL memakai alamat IP, sertifikat server harus mencantumkan alamat itu di bagian *Subject Alternative Name*.
2. Pasang **sertifikat root berumur panjang dari CA internal server** agar verifikasi tetap berfungsi saat sertifikat leaf server yang berumur pendek diganti. Tempel CA root berformat PEM dan kirim satu baris yang hanya berisi `.`. Firmware hanya menerima sertifikat CA, menolak PEM non-CA seperti sertifikat leaf server, dan membatasi ukuran PEM hingga 2.048 byte. Jika endpoint sudah dipercaya oleh bundle CA publik, kirim baris kosong saat diminta memasukkan CA.
3. Tunggu `OUTPUT: website=saved` lalu mulai ulang stasiun. Log saat boot menampilkan `[IoT] website endpoint set over USB`.
4. Masukkan `website-probe`. Stasiun mengirim satu permintaan GET tanpa kunci atau payload. Jika rute ingest hanya menerima POST, `[IoT] probe ... http=405` mengonfirmasi verifikasi TLS dan bahwa rute dapat dijangkau. Periksa heartbeat terautentikasi secara terpisah. Kegagalan TLS menampilkan `http=0` beserta kode kesalahan TLS.

Masukkan `website-endpoint-clear` di kolom **INPUT** yang sama lalu tekan **Enter/Send**. Stasiun
kembali memakai endpoint dari build setelah dimulai ulang. Firmware memverifikasi record dengan
membacanya kembali dari NVS.

<a id="provision-a-gas-flow-meter-station"></a>

### Provisi stasiun flow meter gas

Ikuti langkah power dengan perbedaan berikut.

1. Simpan **Gas turbine flow meter** pada **Meter mode** di stasiun lalu periksa standard flow dan total terhadap layar meter.
2. Daftarkan sumber di website dengan profil `gas-turbine`. Deployment harus memiliki `IOT_GAS_ENABLED=1` dan migrasi 013.
3. Setelah flashing, kartu seharusnya menampilkan **Connected** dalam sekitar 15 detik, karena heartbeat gas berjalan lebih sering daripada heartbeat power.
4. Buka kartu gas di browser. Selama kartu terlihat, website memberikan jendela live dan stasiun mengirim sampel baru kira-kira setiap dua detik. Menutup atau menyembunyikan kartu mengakhiri jendela tersebut.
5. Rekaman per jam pertama tiba sesaat setelah jam UTC bulat berikutnya. Jam yang terlewat tetap kosong dan tidak pernah diperkirakan.
6. Setelah migrasi 014 diterapkan, website mencatat titik tren gas pada slot UTC lima menitan tanpa bergantung pada jendela live. Stasiun memakai sampel segar pertama dari 120 detik pertama setiap slot, menyimpannya di flash, dan mengirim ulang setelah gangguan hingga 14 hari. Grafik hanya menampilkan celah untuk slot tanpa titik yang diambil.

<a id="read-the-station-status"></a>

### Membaca status stasiun

`/api/status` melaporkan uploader di bawah `iot`. `phase` bernilai 0 saat unggahan nonaktif, 1 saat idle
atau sehat, 2 saat request berjalan, 3 saat menunggu retry dan 4 saat diblokir sampai penyebabnya
diperbaiki. `iot.error` menyebut keadaan saat ini dan `iot.heartbeatError` menyimpan kegagalan heartbeat
terakhir agar tetap terlihat.

Untuk sumber gas, `iot.trendSent` menghitung slot yang dikonfirmasi website dan `iot.trendDropped`
menghitung titik tren yang dibuang sejak boot. `iot.trendQueued` dan `iot.trendBacklogOldestUTC`
menunjukkan antrean tersimpan, `iot.trendResent` menghitung titik kiriman ulang yang dikonfirmasi, dan
`iot.trendBacklogDropped` menghitung titik yang belum dikonfirmasi tetapi hilang karena ring tertimpa atau
melewati batas 14 hari. `iot.lastTrendUTC` adalah detik Unix UTC terjadwal dari tren terakhir yang
dikonfirmasi, atau nol sampai konfirmasi pertama. Jika migrasi tren belum diterapkan, titik tetap
mengantre sementara heartbeat, live, dan unggahan per jam terus berjalan.

| Status | Arti | Tindakan |
| --- | --- | --- |
| `iot_header_not_compiled` | Build tidak berisi `iot_credentials.local.h` | Letakkan header di `firmware/include/` lalu build ulang |
| `iot_binding_invalid`, `iot_bearer_length_invalid`, `iot_endpoint_path_invalid` | Header telah diedit atau terpotong | Unduh header baru dan jangan mengeditnya |
| `waiting_for_wifi_rtc` | Belum ada koneksi station atau jam belum valid | Periksa pengaturan jaringan dan status jam di dashboard lokal |
| `waiting_for_meter_mode` | Belum ada mode meter terverifikasi yang tersimpan | Simpan mode meter di stasiun |
| `active_meter_profile_mismatch` | Mode meter tersimpan berbeda dari profil yang dikompilasi. Heartbeat tetap berjalan, pembacaan tidak dikirim | Simpan mode sesuai header, atau flash image yang dibuat untuk meter ini |
| `heartbeat_accepted` | Kontak terautentikasi berjalan | Tidak ada. Pembacaan mengikuti jadwalnya sendiri |
| `heartbeat_accepted_waiting_for_meter` | Kontak website berjalan tetapi belum ada pembacaan Modbus yang baru | Periksa kabel RS485 dan pengaturan meter |
| `heartbeat_device_unauthorized` | Website menolak kunci | Kunci telah diganti atau sumber telah dihapus. Unduh header baru lalu flash ulang |
| `heartbeat_401_upstream_protection`, `heartbeat_403_upstream_protection` | Proxy atau proteksi deployment yang menjawab, bukan aplikasi | Gunakan domain khusus perangkat tanpa proteksi |
| `heartbeat_binding_mismatch`, `cloud_binding_mismatch` | `meter_id` atau `meter_profile` berbeda dari catatan website | Build ulang dengan header milik sumber ini |
| `heartbeat_endpoint_not_found`, `heartbeat_redirect_blocked` | Host salah atau domain melakukan redirect | Daftarkan origin HTTPS akhir |
| `heartbeat_cloud_disabled` | `IOT_ENABLED` mati di website | Minta operator website mengaktifkannya |
| `gas_website_setup_required` | Website belum memiliki tabel atau grant gas | Terapkan migrasi 013 dan set `IOT_GAS_ENABLED=1` |
| `heartbeat_tls_certificate_rejected` | Masalah sertifikat atau jam | Periksa jam terlebih dahulu, lalu sertifikat domain |
| `heartbeat_tls_out_of_memory` | Heap internal yang bersambung tidak cukup untuk TLS. Stasiun mencoba lagi setelah 30 detik | Laporkan nilai heap di `iot` beserta fitur yang aktif |
| `local_memory_wait` | Pengiriman menunggu heap bebas, atau menunggu halaman dashboard atau pemindaian Wi-Fi selesai. Belum ada data yang dikirim dan jeda percobaan tidak bertambah | Tidak ada jika hilang dalam beberapa detik. Jika menetap, salin baris `[Heap]` dan `[HeapUse]` |
| `heartbeat_rate_limited`, `http_rate_limited` | Lebih dari 120 request per menit untuk sumber ini | Pastikan hanya satu stasiun yang memakai `device_id` ini |
| `checkpoint_window_hold` | Unggahan berhenti sejenak di sekitar checkpoint power | Tidak ada. Unggahan berlanjut setelah jendela selesai |
| `clock_ahead_of_website` (4.2.0-rc.2 ke atas) | Jam stasiun lebih cepat lebih dari 240 detik dibanding website, sehingga pembacaan ditahan sementara heartbeat tetap berjalan | Koreksi jam stasiun. Pembacaan berlanjut setelah heartbeat berikutnya diterima |
| `clock_reference_unknown` (4.2.0-rc.2 ke atas) | Jam stasiun baru berubah, atau heartbeat terakhir yang diterima tidak membawa waktu website yang dapat dipakai | Tidak ada jika hilang setelah heartbeat berikutnya. Jika menetap, periksa versi website |
| `stored_record_set_aside` | Website menolak satu rekaman tersimpan. Rekaman berikutnya tetap dikirim, dan stasiun menawarkan rekaman ini lagi setelah restart dan setiap empat jam | Cari `stored record refused` di log serial dan perbaiki penyebabnya di website |
| `event_id_conflict` | Daftar rekaman yang ditolak sudah penuh, dan website juga menyimpan isi berbeda untuk rekaman berikutnya | Hentikan dan selidiki. Biasanya karena `device_id` dipakai ulang |
| `archive_window_exceeded` | Kursor listrik lebih lama dari 30 hari sehingga pengiriman dilanjutkan dari checkpoint yang masih dalam jendela | Rekonsiliasi data lama dengan operator website |

Mulai 4.2.0-rc.2, pembacaan juga menunggu heartbeat pertama yang diterima setelah setiap boot dan
setelah setiap perubahan jam stasiun. Rekaman tersimpan yang ditolak website disisihkan, lalu rekaman
berikutnya dikirim ([Rekaman yang ditolak](#refused-records)).
Sampel live yang ditolak dibuang dan dihitung tanpa menahan rekaman
tersimpan. Penolakan payload heartbeat yang terkonfirmasi mengaktifkan `iot.heartbeatBlocked` dan menjeda
pengiriman, lalu heartbeat diulang setiap 15 menit. Kedua tanda hilang saat permintaan berikutnya
diterima, sehingga perbaikan di website berlaku tanpa kunjungan atau restart. Jika terjadi respons 401
atau 403 terkonfirmasi, pengiriman
pembacaan tertunda sementara stasiun mengulangi heartbeat terautentikasi. Pengiriman dilanjutkan
setelah website menerima heartbeat kembali.

`iot.clockSkewSeconds` adalah waktu website dikurangi waktu stasiun, diukur pada setiap heartbeat yang
diterima. Website menolak pembacaan yang bercap waktu lebih dari lima menit di masa depan, jadi jam
stasiun yang terlalu cepat harus dikoreksi sebelum pembacaan dapat diterima. Gunakan
**Sync RTC from this browser** dari komputer yang jamnya benar.

<a id="refused-records"></a>

#### Rekaman yang ditolak

Website dapat menolak satu checkpoint listrik atau satu jam gas secara tetap, misalnya karena sudah
menyimpan isi lain dengan event ID yang sama (409) atau karena isinya tidak lolos pemeriksaan (400, 413,
atau 415). Stasiun lalu mencatat posisi rekaman itu dalam daftar kecil di flash dan melanjutkan ke rekaman
berikutnya. Rekamannya tetap ada di arsip. Stasiun menawarkannya lagi setelah setiap restart dan setiap
empat jam, sesudah rekaman yang lebih baru terkirim, dan menghapusnya dari daftar saat website
menerimanya. Setelah perbaikan di website, kunjungan ke stasiun tidak diperlukan. Jawaban yang tidak
menyangkut rekaman itu, seperti 401, 403, 429, galat server, atau tidak ada jawaban, tidak menyisihkan
apa pun. Aliran kemudian menunggu dan mencoba lagi.

Dashboard menampilkan jumlah rekaman yang disisihkan. `iot.recordsSetAside` berisi angka yang sama, dan
`iot.setAsideOldestDay` berisi nomor hari UTC rekaman tertua, atau nol. Daftar ini memiliki 16 tempat.
Jika penuh, aliran menunggu pada rekaman berikutnya yang ditolak, `iot.readingsBlocked` aktif, dan stasiun
menawarkan rekaman itu lagi setiap 15 menit, sementara heartbeat dan tren gas tetap berjalan. Ini
melindungi arsip dari website yang menolak semuanya. Hanya 409 yang dapat memberi tempat dalam daftar yang
penuh, dan hanya setelah website menerima rekaman tersimpan lain sejak pergantian sebelumnya. Entri 409
tertua lalu keluar dari daftar, satu baris serial menyebutkannya, dan rekaman itu tidak ditawarkan lagi.

Ada tiga batasan. Jika stasiun restart dengan daftar penuh dan rekaman baru pertama ditolak dengan 409,
aliran menunggu sampai website menerima satu rekaman dari daftar atau rekaman yang menunggu itu. Stasiun
yang kemudian hanya memakai LoRa tidak menawarkan rekaman dalam daftar, karena LoRa dimulai setelah posisi
HTTPS. Registrasi website baru mempertahankan daftar, sehingga kartu baru menerima rekaman itu pada start
berikutnya.

<a id="gas-live-status"></a>

#### Status live gas

Pada `GET /api/status`, `iot.liveUntilUTC` adalah batas waktu dari ACK gas terakhir yang diterima,
`iot.liveLeaseSeenUTC` mencatat kapan batas waktu positif terakhir didekode, dan
`iot.liveIntervalSeconds` adalah interval dari ACK. Batas waktu nol berarti ACK tersebut tidak
memberikan lease. Perubahan sumber waktu atau galat unggahan juga dapat membatalkan lease aktif di
stasiun.

`liveAttempts` menghitung awal POST. `liveAccepted` dan `liveFailures` menghitung hasil, sedangkan
`liveLastHttp` dan `liveLastError` menjelaskan hasil terakhir. HTTP nol berarti permintaan tidak
menghasilkan status HTTP. `liveDropped` mengelompokkan keputusan yang dilewati menjadi `stale`,
`noLease`, `noSample`, atau `sameSample`. Worker menghitung setiap perubahan alasan dan setiap sampel
berbeda dengan alasan yang sama. Kondisi yang bertahan tanpa sampel baru dihitung sekali.

`lastLiveSentUTC`, `lastLiveCapturedUTC`, dan `lastLiveSampleAgeMs` mencatat awal POST dan sampel yang
dipilih. `lastGasSampleQueuedUTC` mencatat waktu antre sampel gas segar terbaru yang dikonsumsi worker,
sedangkan `lastGasSampleAgeMs` adalah umurnya sejak respons Modbus. Cap waktu menggunakan detik UTC.
Nilai nol berarti cap waktu belum tersedia. Field heap `heap`, `heapMin`, dan `heapLargest` menggunakan
byte.

Baca **OUTPUT Arduino IDE Serial Monitor** pada **115200 baud**. Baris `[Gas live status]` muncul tiap
menit selama worker gas berjalan. Urutan `drops` adalah stale/no lease/no sample/same sample, dan
`effective` adalah batas waktu lokal yang aktif. Salin OUTPUT ke percakapan dukungan saat melaporkan
masalah.

<a id="diagnose-https-delivery"></a>

### Mendiagnosis pengiriman HTTPS

TLS memvalidasi sertifikat server, hostname, dan waktu. Periksa kode transport dan respons heartbeat
yang terverifikasi sebelum menyatakan data telah diterima. Ukur heap internal bebas dan blok berurutan
terbesarnya saat Wi-Fi, LoRa, dan browser aktif. Field PSRAM bernilai nol pada Heltec.
[Uji lapangan](VALIDATION.md)

Saat perangkat menyala dan setelah jam perangkat berubah, pengiriman pembacaan langsung dan arsip
menunggu heartbeat yang diterima dengan acuan waktu situs yang dapat digunakan. Uplink menampilkan
status heartbeat hingga situs menerima heartbeat pertama. Setelah itu, `clock_reference_unknown` berarti
respons heartbeat tidak memberikan acuan waktu yang dapat digunakan atau jam perangkat berubah sejak
respons itu diterima. Status `clock_ahead_of_website` muncul jika jam perangkat mendahului jam situs
lebih dari 240 detik. Heartbeat tetap dikirim selama penundaan akibat jam dan setelah penolakan payload
pembacaan terkonfirmasi. Setelah penolakan otorisasi atau ketidakcocokan konfigurasi yang terkonfirmasi,
pembacaan menunggu heartbeat berikutnya yang diterima. Setelah penolakan payload heartbeat itu sendiri,
stasiun mengulang heartbeat setiap 15 menit dan melanjutkan pengiriman begitu website menerimanya.

Stasiun mencetak dua baris pengiriman setiap menit. Baca keduanya di **OUTPUT Arduino IDE Serial
Monitor** pada **115200 baud**. `[HTTPS]` menampilkan status terakhir, penghitung heartbeat, dan
`accepted_without_trends`, yaitu jumlah pembacaan diterima selain titik tren. Nilai `memory_failures`
menghitung permintaan yang kehabisan memori setelah dimulai. Permintaan seperti itu diulang setelah 30
detik dan tidak mengubah jeda percobaan jaringan. `[Upload]` menampilkan keadaan setiap aliran:

| Bagian `[Upload]` | Arti |
| --- | --- |
| `trend sent`, `queued`, `oldest`, `dropped` | Titik tren yang dikonfirmasi sejak boot, yang masih menunggu, slot tertua yang menunggu dalam detik UTC, dan yang dibuang |
| `held=1` | Lima penolakan tren berturut-turut. Titik yang tersisa dipertahankan |
| `http`, `transport`, `tls` | Hasil permintaan tren terakhir. HTTP nol dengan kode transport berarti tidak ada jawaban |
| `ack day`, `slot`, `waiting` | Rekaman tersimpan terakhir yang dikonfirmasi, dan apakah masih ada yang menunggu jalur ke website |
| `refused=1` | Daftar rekaman yang ditolak sudah penuh, atau tidak dapat dibaca, dan website menolak rekaman berikutnya. Aliran menunggu dan menawarkannya lagi setiap 15 menit |
| `bad_days` | Hari arsip dengan file yang rusak. Filenya tetap di tempat dan hari berikutnya dilanjutkan. File yang gagal dibuka karena sebab sementara tidak dihitung karena stasiun mencobanya lagi |
| `live_refused` | Sampel live yang ditolak website |
| `set_aside` | Rekaman tersimpan yang ditolak website dan akan ditawarkan lagi oleh stasiun, paling banyak 16 |
| `retry_s` | Detik sampai percobaan berikutnya untuk heartbeat, pembacaan, tren, dan semua permintaan, nol jika sudah waktunya |

Stasiun membedakan file yang gagal dibuka dari file yang rusak. Membuka file memerlukan memori, sehingga
langkah itu dapat gagal meskipun filenya utuh. Stasiun kemudian mencoba lagi tanpa melepas hari atau jam
tersebut. File dianggap rusak jika isinya terbaca lengkap tetapi gagal diperiksa, atau jika flash melaporkan
gangguan untuk file itu sedikitnya lima kali selama sedikitnya satu menit. Baris berikut pada
**OUTPUT** yang sama melaporkan keadaan itu:

| Baris | Arti |
| --- | --- |
| `[Gas history] damaged day file kept under a .bad name` | File harian yang rusak menempati lokasi file baru. File itu diganti namanya ke nama pertama yang tersedia dari `.bad` sampai `.bad9`, lalu rekaman jam disimpan di file baru |
| `[Gas history] newest stored hour ... is ahead of the clock ...` | Kesalahan jam sebelumnya menyimpan jam di masa depan. Pengambilan berlanjut saat jam perangkat mencapainya |
| `[Gas history] UTC hour ... cannot be stored (...)` | Rekaman jam itu dilepas dengan alasan di dalam kurung. Jam yang tampak berada di masa depan hanya ditolak jika mendahului jam stasiun, atau jika website memastikan bahwa jam stasiun salah |
| `[Adaptive] archive day ... is damaged` | Pengiriman LoRa melewati hari ini setelah empat percobaan. Filenya tetap di tempat |
| `[Stack] min free bytes: ... uplink=...` | Sisa stack terendah setiap task sejak boot, dicetak setiap menit. `uplink` adalah task HTTPS dan bernilai 0 jika task itu tidak berjalan |
| `[Capture] file of day ... cannot be read now, trying again` | File checkpoint hari itu gagal dibuka. Stasiun tidak memulai hari kosong sebagai gantinya |

<a id="keep-the-key-private"></a>

### Jaga kerahasiaan kunci

Bearer key adalah satu-satunya rahasia yang memungkinkan stasiun menulis ke website. Kunci tersimpan
sebagai teks biasa di header privat dan di flash stasiun yang membawanya. Simpan salinan utama di luar
repositori. Masukkan salinan perangkat ke lokasi build yang diabaikan Git saat membangun image. Berikan
setiap stasiun hanya image miliknya, dan ganti kunci di website jika board hilang atau diserahkan ke
pihak lain. Mengganti kunci langsung menghentikan unggahan dari image lama dengan
`heartbeat_device_unauthorized`.

<a id="lora"></a>

## 8. LoRa bawaan

<p align="center"><img src="../assets/wiring-lora.svg" alt="Pemetaan pin SX1262 bawaan ke GPIO Heltec ESP32-S3." width="920"></p>
<p align="center"><sub><b>Gambar 8.1</b> Pengkabelan logis radio internal menunjukkan SPI, jalur kontrol, sakelar RF, dan TCXO.</sub></p>


<a id="raw-lora-and-antenna"></a>

### Kepemilikan radio, antena, dan pengaturan

Pasang antena yang cocok dengan frekuensi operasi ke U.FL LoRa sebelum mengaktifkan radio. LoRa berawal
nonaktif. SX1262 Heltec varian high-band bekerja pada 863 sampai 928 MHz dengan nilai awal **915,000 MHz**.
DIO2 mengendalikan sakelar RF dan DIO3 mencatu TCXO 1,8 V.
Stack radio yang tersimpan memilih Energy Station wire v1 atau Adaptive-LoRa v7 saat boot. Gunakan bukti
sesuai stack di bawah untuk memastikan koneksi.

<a id="configure-raw-lora"></a>

### Pengaturan melalui website ESP32

1. Buka **Perangkat & arsip → LoRa uplink** dari dashboard lokal. Atur Network ID, ID gateway, ID node yang unik, kunci bersama, dan parameter radio. Cocokkan nilainya di gateway. ID node terpisah dari MAC pabrik dan slave ID Modbus.
2. Simpan pengaturan dan aktifkan radio. Nilai aktif pada panel berasal dari firmware. Pair dan Sample menggunakan konfigurasi tersimpan. State listening menunjukkan driver siap. Pairing membutuhkan ACK terautentikasi untuk sesi aktif.
3. Periksa sampel yang sesuai di penerima. LoRa memakai [format dan autentikasi Energy Station v1](REFERENCE.md#lora-wire-protocol). Gateway LoRaWAN atau penerima yang menjalankan protokol lain membutuhkan firmware yang kompatibel dengan kontrak tersebut.

<a id="half-duplex-operation-and-offline-records"></a>

### Half duplex dan arsip offline

Dashboard diakses melalui Wi-Fi. LoRa mengirim telemetri dan checkpoint yang diminta dari task radionya
sendiri di core 0. Core 1 menangani akses meter dan arsip. CAD, batas airtime bersama, timeout ACK, dan
retry dapat menunda pengiriman. Checkpoint tetap tercatat secara offline, dan gateway dapat meminta
tanggal yang tersedia. Baca [topologi penerima bersama](REFERENCE.md#lora-point-to-multipoint) sebelum
memasang beberapa node.

<a id="check-the-installed-link"></a>

### Pemeriksaan lapangan

Cocokkan kanal serta modulasi kedua sisi. Periksa ACK HELLO yang valid, lalu cocokkan sampel di gateway
dengan ID node, profil meter, dan timestamp. Periksa ACK, RSSI/SNR, retry, CRC, serta counter
autentikasi secara terpisah. Jalankan bersama pengujian Wi-Fi AP dan station untuk memeriksa kerja kedua
radio pada board target.

Sediakan cadangan arus dan decoupling untuk lonjakan saat transmisi. Periksa tegangan aktual di board
saat Wi-Fi dan LoRa berbeban jika terjadi reset.

<a id="lora-identifiers"></a>

### Identitas LoRa

ID radio terpisah dari binding website. Pengaturan berikut berlaku untuk Energy Station wire v1.

| Pengaturan | Aturan |
| --- | --- |
| Network ID | Nilai yang sama di gateway dan semua stasiun yang berbagi gateway tersebut |
| Gateway ID | ID milik gateway, bawaan `1`. Semua stasiun menunjuk ke nilai yang sama |
| Node ID | Unik per stasiun di dalam satu network. Jangan biarkan beberapa stasiun memakai nilai pabrik `2` |
| Key | Kunci 32 byte yang hanya dibagi antara stasiun ini dan gatewaynya, dimasukkan melalui dashboard yang terotorisasi |

Simpan tabel sederhana yang memetakan setiap node ID LoRa ke `device_id` website-nya. Gateway yang
meneruskan pembacaan ke website membutuhkan pemetaan ini, dan ID radio saja tidak pernah membuktikan
sebuah frame milik sumber website yang mana. Aturan praktisnya, beri nomor node sesuai akhiran `nn` pada
`device_id`, misalnya node `3` untuk `uniland-a-gas-03`.

Mulai 4.2.0-rc.2 stasiun dapat memakai protokol terjadwal Adaptive-LoRa v7 sebagai pengganti wire v1.
Pilih di panel **Adaptive-LoRa v7** setelah menyimpan credential client milik stasiun, lalu reset
stasiun. Client ID mengikuti registry Adaptive-LoRa, sehingga dengan gateway `1` client ID yang dapat
dipakai adalah `2` sampai `129`, dan tabel node ke `device_id` yang sama tetap berlaku.
[Client Adaptive-LoRa v7](#adaptive-lora)

Setiap slot Adaptive-LoRa membawa satu rekaman dalam format
[payload aplikasi LoRa v1](REFERENCE.md#lora-application-payload). Gateway mengubahnya menjadi JSON
website yang sama dengan yang akan dikirim stasiun lewat HTTPS.

<a id="gateway-engineering"></a>

### Rujukan teknis gateway

Untuk implementasi, lihat [protokol Energy Station](REFERENCE.md#lora-wire-protocol),
[topologi point-to-multipoint dan airtime](REFERENCE.md#lora-point-to-multipoint), serta
[serah terima gateway ESP32-C3](REFERENCE.md#c3-gateway-handoff). Instalasi dengan beberapa node berbagi
satu kanal RF dan anggaran airtime. Tetapkan ID node yang unik dalam jaringan dan ukur koeksistensi saat
Wi-Fi dan radio aktif.

<a id="adaptive-lora"></a>

### Client Adaptive-LoRa v7

<p align="center"><img src="../assets/adaptive-lora-sequence.svg" alt="Pertukaran beacon, permintaan slot, grant, data terenkripsi, dan bitmap dengan profil yang sama." width="920"></p>
<p align="center"><sub><b>Gambar 8.2</b> Bitmap bertanda tangan dari gateway mengonfirmasi penerimaan sebelum stasiun menyimpan kursor pengiriman persisten.</sub></p>


Adaptive-LoRa v7 memberi slot transmisi terjadwal dan mengonfirmasi rekaman terenkripsi dengan bitmap
bertanda tangan. Gateway dikelola dalam repositori Adaptive-LoRa terpisah.
[Protokol Adaptive-LoRa](REFERENCE.md#adaptive-lora-protocol)

<a id="adaptive-core-ownership"></a>

#### Posisinya di firmware

Hanya satu protokol yang dapat memegang SX1262. Saat boot, core 1 membaca pilihan protokol sebelum membuat task radio. Jika Adaptive dipilih, wire v1 hanya memiliki status nonaktif. Konfigurasi Adaptive yang tidak valid tidak mengaktifkan radio lain. Untuk menghapus credential, simpan Energy Station v1 lalu restart terlebih dahulu. Pengaturan yang baru disimpan belum mengganti task yang aktif.

| Bagian | Core | Tanggung jawab |
| --- | --- | --- |
| `adaptive_lora_link.cpp` | 0 | SX1262, interrupt DIO1, pelacakan beacon, timing slot, tanda tangan dan enkripsi melalui `RadioDriver`, `SecureLink` dan `MulticlientLink` dari upstream |
| Bagian Adaptive di `main.cpp` | 1 | Catatan protokol, penyimpanan credential, pembacaan arsip, pemilihan rekaman, cursor pengiriman |
| `adaptive_lora_sender.h` | 1 | Aturan penawaran, pengulangan dan penghentian, diuji secara native |
| `adaptive_lora_web.cpp` | 0 | Route dashboard dan objek status `adaptiveLora` |

Core 0 tidak pernah membuka NVS. Core 1 membaca credential sekali saat boot, memvalidasinya, lalu
menyerahkan salinannya ke task radio. Di sana adapter penyimpanan di memori menyajikannya ke loader
`NvsConfigStore` dan `SecureLink` dari upstream, yang tetap menjadi penentu apakah credential dapat
dipakai. Task radio berjalan pada prioritas 5 agar handshake HTTPS dan pekerjaan dashboard di core 0
tidak menunda slot, dan task ini memberi giliran setiap milidetik. Waktu selesai interrupt dicatat oleh
driver upstream, sehingga periode polling ini tidak menggeser timing slot.

<a id="set-up-a-station"></a>

#### Menyiapkan stasiun

1. Di terminal komputer tepercaya, gunakan `tools/secure_provision.py` pada commit upstream `c95ee94` dengan `--workload application`, batas 32 byte dan profil RF lokasi yang telah disetujui. Simpan CSV di direktori privat di luar repositori. Jangan gunakan mode sintetis bawaan.
2. Provisi gateway dengan `gateway-1.csv` mengikuti prosedur Adaptive-LoRa. Jangan pernah menyalin file itu ke stasiun. Isinya kunci penanda tangan jaringan dan semua kunci client, dan stasiun menolaknya dengan `gateway_credential_refused`.
3. Buka dashboard stasiun, masuk ke **Adaptive-LoRa v7**, pilih `client-<id>.csv` milik stasiun tersebut lalu tekan **Simpan credential**. Dashboard kemudian menampilkan network, gateway dan node ID serta tag pendek. Bandingkan tag dengan stasiun lain dari generasi yang sama bila perlu memastikan keduanya berasal dari satu kali pembuatan.
4. Pilih **Adaptive-LoRa v7** sebagai protokol, pilih opsi kWh live dan tekan **Simpan protokol**. Pilih **Restart perangkat** di **Penyimpanan dan restart** atau tekan RST. Panel Adaptive-LoRa menampilkan protokol yang aktif setelah restart. Untuk menggunakan kembali kontrol radio Energy Station v1, simpan **Energy Station v1** lalu restart.
5. Setelah reset, fase link berubah dari **Mencari beacon gateway** menjadi **Tersinkron dengan gateway** begitu gateway berjalan dan berada dalam jangkauan. Checkpoint dan rekaman gas per jam kemudian dikirim dari arsip ke gateway.

Simpan tabel yang memetakan setiap client ID ke `device_id`, `meter_id` dan `meter_profile` website
milik stasiun tersebut. Gateway memerlukannya untuk meneruskan rekaman ke website. Lihat
[Menghubungkan stasiun ke website](#station-to-website).

<a id="what-the-station-sends"></a>

#### Apa yang dikirim stasiun

Setiap slot DATA LoRa membawa satu [payload aplikasi v1](REFERENCE.md#lora-application-payload)
berukuran paling besar 32 byte, yaitu batas per client pada build upstream.

- **Mode power** mengirim setiap checkpoint yang terekam setelah cursor pengiriman, mulai dari yang tertua, dalam jendela 30 hari yang sama dengan uploader HTTPS.
- **Mode gas** mengirim setiap rekaman gas per jam setelah cursor, dalam masa simpan gas 62 hari.
- **kWh live** dalam mode power mengikuti jalur yang sedang aktif. Checkpoint yang tersimpan mendapat prioritas. Setiap jalur menyimpan posisi pengirimannya sendiri, sehingga website dapat menerima rekaman melalui salah satu jalur dan mengenali pengiriman ulang.
- **Jalur bergantian.** Jika kedua jalur sudah disiapkan, Heltec V3 menjalankan satu jalur setiap kali boot. Saat dinyalakan, stasiun mulai dengan Wi-Fi jika firmware sudah memuat header website dan jaringan stasiun sudah dikonfigurasi. Jika salah satunya belum siap, stasiun mulai dengan LoRa. Pada giliran Wi-Fi, heartbeat yang diterima dihitung sebagai keberhasilan selama tidak ada rekaman tersimpan yang menunggu konfirmasi website lebih dari 10 menit. Setelah waktu minimum sejak boot terpenuhi, stasiun restart ke LoRa jika tidak ada heartbeat yang memenuhi syarat atau jika rekaman tertua belum diterima dalam batas waktu tunggu. Heartbeat sebelumnya tidak memperpanjang batas waktu rekaman, tetapi rekaman tersimpan yang diterima memulai ulang batas itu, sehingga antrean yang masih berkurang tidak memicu perpindahan. Rekaman yang ditolak website, atau yang ditahan karena jam stasiun mendahului jam website, juga tidak memicu perpindahan karena jalur LoRa berakhir di website yang sama. Pada giliran LoRa, stasiun restart ke Wi-Fi jika Beacon gateway tidak diterima atau rekaman masih menunggu konfirmasi gateway hingga batas waktu yang sama. Stasiun juga mencoba Wi-Fi setelah 60 menit di LoRa. Jika giliran Wi-Fi gagal dan giliran LoRa berikutnya juga gagal, batas waktu tunggu naik dari 10 ke 20, 40, lalu maksimal 60 menit. Keberhasilan pada salah satu jalur mengembalikan batas ke 10 menit. Mode dan batas waktu tunggu hanya dipakai kembali setelah restart lewat perangkat lunak. Jika Adaptive-LoRa gagal dimulai, stasiun segera melanjutkan HTTPS. Pemilihan Wi-Fi untuk restart berikutnya hanya berlaku jika jaringan stasiun sudah dikonfigurasi. Log serial mencatat mode saat boot dan alasan setiap perpindahan. Perpindahan ditunda jika pengambilan terjadwal kurang dari satu menit lagi atau jendelanya sedang terbuka. Pada mode gas, perpindahan juga menunggu paling lama 10 menit untuk rekaman per jam yang belum tersimpan di flash.

Rekaman durable tetap dalam proses sampai bitmap bertanda tangan dari gateway menandainya diterima. Baru
setelah itu stasiun menulis cursor pengiriman dengan penulisan LittleFS dua bank yang diverifikasi.
Hasil missing atau unknown membuat byte yang sama ditawarkan lagi setelah 15 detik, sehingga rekaman
tidak pernah terlewat karena hasil radio. Tiga penolakan `NOT_ADMITTED` berturut-turut menghentikan
pengiriman dengan `payload_not_admitted`, yang berarti build gateway mengumumkan budget payload lebih
kecil dari yang diharapkan stasiun. kWh live adalah snapshot dan dibuang alih-alih diulang.

Rekaman yang diterima berarti callback penerima di gateway sudah mengambilnya. Hal itu belum membuktikan
website sudah menyimpannya, sehingga gateway harus menyimpan dan meneruskan rekaman secara idempoten.
JSON checkpoint dan gas per jam yang dibangun dari payload identik byte demi byte dengan body HTTPS
milik stasiun, sehingga rekaman yang sampai ke website lewat kedua jalur tetap tersimpan satu kali.
Event ID kWh live berbeda menurut jalurnya: boot ID LoRa memiliki bit teratas bernilai 1 dan boot ID
HTTPS bernilai 0.

<a id="read-adaptive-lora-status"></a>

#### Membaca status

Pada panel Adaptive-LoRa, **Jalur aktif** menunjukkan jalur utama. **Berhasil terakhir** menampilkan waktu dalam detik sejak keberhasilan HTTPS terautentikasi dan sejak ACK gateway terakhir. ACK gateway mengonfirmasi penerimaan di gateway. Periksa kartu website untuk memastikan rekaman dari gateway sudah tiba. Kolom ini terdapat di `adaptiveLora.delivery` pada `GET /api/status`.

| Kolom | Arti |
| --- | --- |
| `activeStack`, `storedStack`, `rebootRequired` | Protokol yang sedang dipakai, protokol setelah reset berikutnya, dan apakah keduanya berbeda |
| `credential.stored`, `credential.error` | Apakah credential client yang valid tersimpan, dan alasannya jika tidak |
| `link.phase` | `off`, `config_error`, `radio_error`, `searching`, `online` atau `stale` |
| `link.error` | Error loader upstream, misalnya `security_invalid_record` |
| `link.gatewayAgeMs`, `link.rssi`, `link.snr`, `link.dataSf` | Umur dan kualitas frame gateway terakhir serta spreading factor DATA saat ini |
| `delivery.stream`, `delivery.cursorDay`, `delivery.cursorIndex` | Arsip yang dikirim dan rekaman terakhir yang dikonfirmasi |
| `delivery.offered`, `accepted`, `retried` | Penghitung penawaran sejak boot |
| `delivery.transport`, `delivery.httpsAgeS`, `delivery.loraAgeS` | Jalur utama dan detik sejak keberhasilan terakhir pada tiap jalur |
| `delivery.error` | `archive_read_retry`, `record_time_in_future`, `archive_corrupt_needs_review`, `archive_window_exceeded`, `payload_not_admitted` dan sejenisnya |
| `link.stackFreeMin` | Sisa stack terendah task radio dalam byte |

<a id="fixed-radio-settings"></a>

#### Profil radio

Kedua sisi harus memakai profil RF yang sama, BW 125 kHz, kontrol SF9, DATA SF7 sampai SF10, CR 4/5, preamble 8, sync 0x12 dan CRC dua byte. Profil yang tidak lengkap menonaktifkan radio.

<a id="adaptive-build-dependency"></a>

#### Dependensi build

Eksperimen memakai Adaptive-LoRa 0.3.0-alpha.1, wire 7, jadwal 4. Lihat [FRESHNESS / ROTATION](../engineering/LORA_EXPERIMENTAL_V0_1_0.md).

<a id="adaptive-evidence-and-limits"></a>

#### Batas bukti saat ini

Semua hasil berasal dari host test dan build firmware. Belum ada pertukaran RF antara firmware ini dan
gateway Adaptive-LoRa fisik yang tercatat, dan penerusan dari gateway ke website adalah langkah terpisah
di repositori Adaptive-LoRa. NVS bawaan tidak terenkripsi, sehingga siapa pun yang memiliki akses fisik
ke flash dapat membaca kunci client, sama seperti credential lain di board ini.

<a id="adaptive-station-records"></a>

#### Catatan di stasiun

Tiga catatan kecil menyiapkan stasiun untuk client Adaptive-LoRa. Ketiganya didefinisikan dan diuji di
[`adaptive_lora_store.h`](../../firmware/include/adaptive_lora_store.h), dan runtime di atas memakainya.

**Pilihan stack.** Dua bank NVS, `lstk_a` dan `lstk_b` di namespace `fort`, menyimpan stack LoRa yang
dipilih, kebijakan telemetry dan interval telemetry, masing-masing dengan penghitung generasi dan
checksum. Bank valid yang paling baru dipakai. Jika belum ada catatan, stasiun tetap memakai Energy
Station wire v1. Jika catatan ada tetapi tidak satu pun dapat dibaca, stasiun juga tetap memakai wire v1
dan melaporkan kerusakannya, sehingga catatan yang rusak tidak pernah memindahkan radio ke Adaptive-LoRa
secara tidak sengaja.

| Kolom | Nilai | Bawaan |
| --- | --- | --- |
| Stack | wire v1, Adaptive-LoRa v7 | wire v1 |
| Kebijakan telemetry | mati, hanya saat HTTPS offline, selalu | hanya saat HTTPS offline |
| Interval telemetry | 10 sampai 1440 menit | 10 menit |

**Credential client.** Unggah hanya CSV client skema 3 dan AL08. Core 1 menyimpan kedua blob sekaligus dalam `alora_sec/client4` dan batas sesi dalam `floor4`. Data lama tetap tersedia untuk rollback. Perintah hapus menghapus kedua versi. Jangan unggah CSV gateway.

**Cursor pengiriman.** Catatan 24 byte mengingat catatan durable terakhir yang diterima link
Adaptive-LoRa, terpisah untuk checkpoint power dan rekaman gas per jam. Catatan ini menyimpan stream,
hari, slot atau jam, nomor urut dan identitas credential, yaitu gabungan network, gateway dan node ID
dengan generasinya. Cursor yang ditulis dengan credential lain diabaikan, sehingga credential baru
memulai riwayat pengirimannya dari awal. Website menghapus duplikat event durable yang dikirim ulang
berdasarkan `device_id` dan `event_id`, sehingga pengulangan tersebut aman.

Cursor gas yang lebih tua dari rentang retensi melanjutkan dari jam tertua yang masih tersedia. Gunakan
bab 6 untuk merencanakan ekspor sebelum gangguan panjang. Checkpoint listrik di luar batas kontrak tetap
lokal dan menambah skippedInvalid.

<a id="data-integrity"></a>

## 9. Integritas dan pemulihan data

<p align="center"><img src="../assets/storage-pipeline.svg" alt="Alur penyimpanan dari core 1 melalui NVS dan LittleFS serta slot pemulihan." width="920"></p>
<p align="center"><sub><b>Gambar 9.1</b> Core 1 menulis checkpoint ber-CRC melalui NVS dan LittleFS yang diverifikasi serta mempertahankan data pemulihan saat perangkat dimulai ulang.</sub></p>


<a id="storage-after-a-power-cut"></a>

### Penyimpanan setelah listrik padam

<p align="center"><img src="../assets/power-recovery.svg" alt="Penyimpanan rekaman ber-CRC dan pemilihan kandidat pemulihan saat restart." width="920"></p>
<p align="center"><sub><b>Gambar 9.2</b> Pemulihan setelah perangkat menyala ulang mempertahankan checkpoint valid dan memulai interval kontinuitas baru.</sub></p>


Setelah listrik padam, periksa kondisi penyimpanan dan ekspor rekaman yang berhasil dipulihkan sebelum
pemeliharaan. Saat boot, logger memeriksa CRC dan memulihkan salinan yang masih utuh. Pembacaan yang
tertahan di RAM atau penulisan yang terputus bisa hilang. NVS dan LittleFS menyimpan salinan terpisah
pada satu chip flash. Pemulihan memerlukan sedikitnya satu salinan utuh.

Data utama adalah sepuluh checkpoint kWh kumulatif harian dengan timestamp request/response, counter
mentah, nilai engineering dan identitas meter/rasio. Capture tidak disimpulkan dari angka terakhir
browser. Sembilan interval konsumsi lama tetap menjadi analisis terpisah.

<a id="configuration-and-archive-recovery"></a>

### Pemulihan konfigurasi dan arsip

Konfigurasi meter/Wi-Fi memakai bank generation dengan readback dan status salinan bermasalah. Unit baru
menunggu save meter terkonfirmasi. Staging lama tidak boleh menurunkan versi arsip atau mengganti
checkpoint immutable yang bertentangan. Payload dalam dan schema capture tetap mengikuti kontrak
existing. Lihat [kesiapan fleet](VALIDATION.md) untuk migrasi, downgrade dan batas instalasi pertama.

<a id="findings-corrected-in-340"></a>

### Temuan yang diperbaiki pada 3.4.0

| Temuan | Risiko sebelumnya | Perbaikan |
| --- | --- | --- |
| Simpan NVS hanya memeriksa jumlah byte hasil tulis | Record disebut durable sebelum isinya diperiksa | Baca ulang panjang dan seluruh byte sebelum menandai terverifikasi |
| Staging valid dapat dibuka lagi dengan truncation | Gangguan berikutnya dapat merusak staging terbaru | Validasi dan promosikan staging sebelum namanya dipakai ulang |
| Promosi backup mempercayai berkas utama | Berkas utama rusak dapat menggantikan backup valid | Validasi salinan dan karantina record ditolak dalam nama `.bad` terbatas |
| Recovery memilih salinan valid pertama | Alternatif lebih baru dapat terlewat | Bandingkan tanggal, revision dan generation |
| Konfigurasi meter rusak dapat memakai default | Respons valid dari alamat yang ditebak dapat ditafsirkan dengan profil salah | Hentikan produksi sampai konfigurasi terverifikasi disimpan, dengan log/web/diagnostik tetap tersedia |
| Interval lama hanya diperiksa ukuran, magic dan CRC | NaN atau flag complete tidak konsisten belum ditolak | Validasi tanggal, angka, representasi boolean dan kualitas |
| Beberapa setting belum memakai baca ulang konsisten | Perubahan RAM dianggap tersimpan | Gunakan verifikasi tulis/baca ulang dan laporkan kegagalan |

Register, ID profil immutable, pembaca schema capture 1/2/3, CT/PT dan jadwal tidak diubah. Pengaturan
LoRa memakai record dua bank tersendiri.

<a id="capture-and-persistence"></a>

### Saat checkpoint disimpan

Core 1 menerima sampel setelah FC03 dan profil meter memvalidasinya. Request/response harus memenuhi
jendela lima detik. Titik yang sudah ditangkap tidak ditimpa lagi pada hari tersebut.

Owner menyusun record schema 3 berukuran 446 byte beserta CRC16. Blob NVS ditulis lalu hasil baca ulang
dibandingkan. Record juga ditulis ke `/capture.pending`, di-flush, diperiksa byte-nya, lalu dipromosikan
ke `/c<day>.bin` menggunakan salinan yang telah divalidasi. Berkas utama hasil promosi divalidasi lagi
sebelum backup dihapus. Bila validasi akhir gagal, backup tetap tersedia. Staging valid diselamatkan
sebelum namanya dibuka ulang. Staging **rusak** di `/capture.pending` kini dipindahkan ke nama karantina
`.bad` sampai `.bad9` yang masih tersedia sebelum percobaan tulis dengan truncation. Ketika rename gagal
atau semua nama penuh, penulisan gagal secara aman tanpa menghapus buktinya. Karantina yang sudah terisi
dapat membuat promosi berhenti agar bukti tidak ditimpa. Salinan lain yang terverifikasi tetap dapat
melindungi capture, sedangkan status storage terganggu sampai pemulihan berhasil.

Penyimpanan NVS interval lima menit kini memverifikasi isi record terlebih dahulu dan tidak menulis
ulang byte yang identik. Record berubah, rusak, tidak ada, atau gagal dibaca tetap menggunakan jalur
tulis dan readback tervalidasi. CSV legacy juga membandingkan seluruh isi file dengan batas buffer,
sedangkan file staging tersisa atau file yang korup tetap melewati proses promosi setelah verifikasi
ulang. Kebijakan ini mengurangi penulisan flash yang tidak perlu tanpa mengubah jadwal capture utama.

Capture disebut durable ketika sedikitnya satu salinan saat ini lolos jalur penyimpanan. Status NVS,
berkas dan sumber recovery boot ditampilkan terpisah. Hasil tulis/baca ulang tidak membuktikan suplai
akan tetap sesuai spesifikasi setelahnya. Status ini merupakan verifikasi software, bukan jaminan
hardware terhadap mati listrik.

<a id="checkpoint-retention-and-recovery"></a>

### Retensi dan pemulihan checkpoint

Core 1 menjadi pemilik tunggal mutasi rekaman serta Preferences. Setiap hari dikodekan menjadi 446 byte
dengan schema 3 little-endian eksplisit, penanda jadwal, nomor hari/revisi/generasi, sepuluh baris
berukuran tetap dan CRC16. Format tidak bergantung pada padding struktur C++. Setiap rekaman menyimpan
waktu UTC bracket, counter raw, kWh kumulatif, metadata serial, rasio serta generasi kontinuitas.
Decoder memeriksa CRC, schema, kalender, batas waktu dan kesesuaian angka dengan sumbernya.

Record yang berubah segera ditulis ke key NVS `captures` serta `/c<day>.bin` pada LittleFS. File
sementara yang sudah di-flush diperiksa sebelum dipasang, dengan kebijakan rename yang mempertahankan
backup saat operasi gagal. Saat boot, pemulihan membandingkan record sah dari NVS, arsip, backup, file
sementara serta hari sebelumnya. Data rusak tidak memicu format otomatis.

Jika filesystem gagal mengarsipkan satu hari, satu hari sebelumnya dapat dilindungi lewat `capture_prev`
sementara hari berjalan memakai `captures`. Pergantian berikutnya diblokir bila akan menimpa hari lama
yang belum berhasil diarsipkan. UI menampilkan kebutuhan pemeriksaan storage dan mempertahankan data
yang tersedia untuk diunduh. Storage gagal dicoba kembali, sementara record NVS yang sudah tersimpan
identik tidak ditulis ulang pada setiap retry. Arsip yang berhasil mengikuti rentang retensi 31 hari.

Jika checkpoint tersimpan melampaui batas kontrak unggahan, website akan menolaknya secara permanen.
Karena itu HTTPS dan Adaptive-LoRa menyimpan catatan tersebut hanya secara lokal, melaporkan
`power_checkpoint_payload_invalid` (HTTPS) atau menambah `skippedInvalid` (Adaptive-LoRa), lalu
melanjutkan ke checkpoint berikutnya agar catatan selanjutnya tidak tertahan. Catatan lokal tetap
tersedia untuk ekspor CSV.

Upgrade mempertahankan key NVS `day` serta `/d<day>.csv` milik interval lama. Konfirmasi format fisik
setelah mount gagal menghapus arsip filesystem, termasuk hari checkpoint, sehingga unduh data yang masih
tersedia terlebih dahulu. Perilaku putus daya NVS serta filesystem masih perlu diterima pada perangkat
melalui [COMMISSIONING](#commissioning-evidence).

<a id="restart-and-a-multi-day-outage"></a>

### Restart dan gangguan beberapa hari

Firmware tidak memformat filesystem gagal secara otomatis. Prosedur fisik menahan tombol untuk menghapus
arsip tetap merupakan tindakan recovery yang disengaja.

Recovery memeriksa NVS, berkas utama, backup dan staging yang selesai di-flush. Penemuan tanggal arsip
berbeda ke-65, termasuk tanggal yang lebih baru daripada seluruh indeks, selalu menandai recovery tidak
lengkap (tidak boleh diam-diam menggeser tanggal tertua). Pemindaian direktori dapat meninjau sampai
4.096 entri dan mengurutkan 64 hari arsip terbaru tanpa bergantung pada urutan direktori. Jika batas
terlampaui, terdapat lebih dari 64 hari produksi berbeda atau mutex/root gagal, status recovery tidak
lengkap dan pergantian hari capture **serta penulisan arsip filesystem** diblokir tanpa menghapus
salinan NVS. Record terpotong, CRC salah, energi non-finite, metadata invalid atau timestamp di luar
jendela ditolak. Record valid terbaru dipulihkan dan kontinuitas diputus. Capture lengkap tetap
disimpan, sedangkan jadwal terlewat tanpa capture menjadi missed. Angka terlambat tidak digunakan untuk
mengisi pengukuran masa lalu.

Sebelum pergantian hari, hari saat ini harus masuk arsip atau slot NVS hari sebelumnya yang dilindungi.
Saat filesystem gagal, satu hari sebelumnya dapat menunggu di sana. Jika kedua slot recovery terisi,
rollover berikutnya diblokir agar hari lama tidak tertimpa. Gangguan penyimpanan berkepanjangan dapat
menghentikan capture baru. Periksa backlog dan recovery sebelum meninggalkan ruang panel.

Interval lama yang pulih dalam status ACTIVE diinterupsi dan tidak dinyatakan lengkap. NVS interval
disimpan saat perubahan kualitas dan periodik lima menit, sehingga analisis berjalan dapat tertinggal
dari RAM. CSV merupakan ekspor dengan promosi backup, bukan record primer dengan CRC sendiri. CSV tetap
dapat diperiksa tetapi tidak dipakai mengarang capture primer tepercaya.

<a id="power-dips-and-hardware-limits"></a>

### Power dip dan batas hardware

SDK yang dipin mengaktifkan brownout detector dan build utama menolak konfigurasi yang mematikannya. Log
boot dan dashboard menampilkan alasan reset Espressif. Brownout merupakan klasifikasi reset, bukan
rekaman tegangan terkalibrasi atau daftar semua gangguan suplai. Padam cepat dapat terlihat sebagai
POWERON pada boot berikutnya. Baterai DS3231 menjaga jam, bukan menyalakan ESP32 atau menyelesaikan
penulisan flash.

Board ini belum memiliki masukan power-fail atau energi cadangan dengan hold-up terjamin. Interrupt
tidak dapat menyimpan setelah energi yang dibutuhkan habis. Perlindungan lebih kuat memerlukan suplai
stabil dan supervisor/UPS hardware dengan hold-up yang diukur pada beban gabungan Wi-Fi/radio. Nilai
kapasitor saja belum membuktikan hold-up cukup. Cabang SX1262 membutuhkan margin dan decoupling pada
[panduan wiring](#raw-lora-and-antenna).

Espressif mendokumentasikan
[pemulihan NVS setelah kehilangan daya](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/api-reference/storage/nvs_flash.html),
termasuk kemungkinan hilangnya key yang sedang ditulis. Hal ini tidak menghapus keausan flash, kerusakan
elektris atau batas tegangan. Ekspor dan gateway yang benar-benar menyimpan record tervalidasi menambah
pilihan recovery. ACK radio saja belum membuktikan commit database.

<a id="verification-and-bench-acceptance"></a>

### Validasi dan uji perangkat

Suite native menguji semua posisi truncation pada bank LoRa 80 byte dan record primer 446 byte.
Cakupannya termasuk hasil tulis yang mengaku sukses tetapi salah, korupsi baca ulang, generation,
kegagalan validasi akhir yang tetap mempertahankan backup serta kegagalan antaroperasi promosi dengan
salinan utama valid/rusak. Suite sebelumnya memeriksa korupsi byte, titik immutable, RTC invalid, reboot
dan rollover terlindungi. Ini model fault-injection, bukan simulasi elektris flash fisik.

Untuk bench, ekspor data lama dan gunakan meter/counter referensi. Lakukan power cycle di luar/dalam
jadwal, lalu putuskan suplai pada variasi jeda ketika menyimpan capture/setting. Bandingkan sumber
recovery, flag terverifikasi, raw/source dan CSV. Hasil harus sama dengan salah satu versi lengkap atau
tetap missing, tanpa NaN, nol buatan atau interval complete palsu. Ulangi dengan storage penuh/tidak
dapat di-mount dan pastikan hari sebelumnya terlindungi. Untuk power dip, catat tegangan rail dan alasan
reset pada pengujian suplai rendah yang terkendali.

Pengujian software tidak melakukan pemutusan daya fisik, endurance, transien regulator atau TX RF.
[VALIDATION](VALIDATION.md) memuat hasil aktual dan pekerjaan hardware yang tersisa.

<a id="cloud-ack-cursor-and-rtc-backward-day-repair"></a>

#### Cursor ACK HTTPS dan perbaikan RTC mundur

Jika uplink HTTPS langsung aktif, perbaikan RTC menuju hari yang lebih awal hanya diizinkan ketika
`iot.cursorVerified=true`: pencarian cursor ACK tersimpan setelah boot sudah memberi jawaban.
Cursor yang ditulis dengan registrasi website sebelumnya juga dianggap sah, begitu pula jika kedua file
memang tidak ada. `archiveReady=true` hanya menandakan filesystem berhasil di-mount, bukan
bukti cursor ACK sehat. Jika kedua file cursor rusak, upload dimulai lagi dari rekaman tersimpan tertua,
sehingga tidak ada rekaman belum terkirim yang tersembunyi dan perbaikan diizinkan. Selama
file belum dapat dibaca, perbaikan diblokir dengan `rtc_recovery_ack_cursor_unverified` tanpa mengubah
DS3231 maupun arsip. Sinkronisasi
hari yang sama atau berikutnya tetap berjalan dengan skema flash dan LoRa yang sama.

<a id="dashboard-storage-recovery"></a>

### Pemulihan penyimpanan dari dashboard

Jika LittleFS gagal dimuat, stasiun mengarahkan beranda ke `/storage-recovery` yang dapat dibuka tanpa
OLED atau tombol. Kontrol yang sama ada di **Perangkat & arsip → Penyimpanan dan restart** pada
`/dashboard`. Pilih **Muat ulang** dahulu. Jika berhasil, pilih **Restart perangkat** agar stasiun
memuat filesystem dan menyelaraskan arsip dengan NVS sebelum melanjutkan pengiriman.

Jika percobaan gagal, periksa tabel partisi dan cadangkan arsip yang masih bisa dipulihkan sebelum
memilih **Format** dan mengetik `FORMAT`. Percobaan mount yang gagal biasanya membuka opsi Format. Klasifikasi boot `no_superblock` juga membukanya. Jika
format gagal, jalankan **Muat ulang** lagi sebelum meminta format berikutnya. Tunggu sampai format
berhasil sebelum restart. Format menghapus riwayat listrik dan gas serta posisi pengiriman di LittleFS.
Pengaturan, kredensial, dan checkpoint listrik terverifikasi yang disimpan di NVS tetap ada. Firmware
memblokir pemeliharaan di sekitar jadwal perekaman meter aktif. Jika partisi hilang, periksa layout
flash.

Jika reset terjadi saat LittleFS menulis metadata direktori akar selama format, partisi bisa gagal
dimuat. Mulai 4.2.0-rc.5, tugas akuisisi berhenti dipantau task watchdog selama pemanggilan format dari
dashboard dan langsung didaftarkan kembali setelahnya. Halaman menampilkan
**Sedang memformat LittleFS…** dan menunda permintaan muat ulang dan format sampai operasi selesai.

Sebelum memformat volume yang gagal dimuat, pilih **Salin laporan penyimpanan** di halaman pemulihan
atau kartu penyimpanan perangkat. Jika browser memblokir akses clipboard, pilih dan salin JSON yang
tampil di bawah tombol. Tempelkan laporan itu ke chat dukungan bersama log boot serta nama sketch dan
skema partisi terakhir yang di-flash. Petunjuk signature dapat membantu membedakan metadata LittleFS
dari kemungkinan header aplikasi ESP. Laporan ini tidak menentukan byte mana yang bisa dipulihkan.

Partisi yang seluruhnya terbaca `0xFF`, yaitu kondisi setelah penghapusan seluruh chip sebelum flashing,
tidak memiliki filesystem maupun data. Mulai 4.2.0-rc.3 firmware memeriksa seluruh partisi saat boot dan
menginisialisasinya otomatis dalam kondisi itu. Log boot menampilkan `initialized_blank_partition`.
Kegagalan mount lainnya tetap memakai prosedur terkonfirmasi di atas.

Pada tabel partisi Heltec yang sesuai, upload PlatformIO biasa menulis di bawah area LittleFS. Kegagalan
mount setelah flashing dapat terjadi setelah penghapusan seluruh chip, upload filesystem, atau perubahan
lokasi filesystem. Upload aplikasi biasa yang terputus tidak dapat menghapus sebagian area LittleFS yang
terpisah. Penyebab kegagalan mount berulang yang dilaporkan belum dapat dikaitkan dengan upload tertentu
tanpa log dan bukti dari flash perangkat. Ikuti
[prosedur flash yang mempertahankan arsip](#compatible-target).

Salah satu hipotesis yang perlu diperiksa adalah apakah sketch lain pernah di-flash dengan skema partisi
yang berbeda. Pada skema 8 MB bawaan Arduino IDE, SPIFFS dimulai di `0x670000`, sedangkan stasiun
mengharapkan LittleFS di `0x610000`. Pergantian skema dapat mengubah isi rentang flash yang diharapkan
stasiun.

Kasus lapangan yang dibaca dari stasiun pada 2 Desember 2026 terlihat seperti ini: 479 dari 480 sektor
terhapus, termasuk blok 0 dan 1, dan satu sektor pada offset `0x5F000` berisi byte tanpa struktur. Blok
0 dan 1 menyimpan pasangan superblock LittleFS, sehingga jika keduanya terhapus LittleFS tidak memiliki
titik masuk dan tidak ada isi partisi yang dapat dijangkau. Mulai 4.2.0-rc.5 boot mengklasifikasikan
kasus ini sebagai `no_superblock`, mencetak jumlah sektor liar dan menawarkan **Format** di dashboard
dan halaman pemulihan tanpa percobaan ulang terlebih dahulu. Konfirmasi ketik `FORMAT` tetap wajib dan
tidak ada yang diformat otomatis. Penyebab sektor liar tersebut belum diketahui, karena formatter
LittleFS yang dipakai tidak menghapus seluruh partisi.

Ketika LittleFS tidak tersedia, firmware tetap dapat menyimpan checkpoint listrik ke NVS dalam batas
pergantian hari di atas. Riwayat gas tidak bisa disimpan ke flash. Hingga enam catatan per
jam menunggu di RAM selama penulisan flash gagal, dan catatan itu hilang saat restart. Saat catatan ketujuh
tiba, yang tertua dilepas dan log serial menyebutkan jamnya. Pengirim HTTPS yang sudah dikonfigurasi tetap dapat mengirim heartbeat
terautentikasi selama terhubung, tetapi pengiriman arsip dijeda. Adaptive-LoRa menjeda pengiriman
riwayat dan pembaruan posisi pengiriman, sementara kebijakan telemetri langsung yang dikonfigurasi tetap
berlaku.

<a id="physical-initialization"></a>

### Inisialisasi fisik

Untuk partisi kosong yang gagal dimuat, lakukan reset dengan USER terlepas. Tekan USER saat animasi
mulai dan tahan sampai konfirmasi lima detik selesai. Lepaskan lebih awal untuk membatalkan. Format
menghapus arsip LittleFS. Pengaturan NVS tersimpan terpisah.

<a id="diagnostics-and-troubleshooting"></a>

## 10. Diagnostik dan pemecahan masalah

<p align="center"><img src="../assets/troubleshooting-tree.svg" alt="Cabang pemecahan masalah meter, penskalaan, jaringan, situs web, LoRa, dan build." width="920"></p>
<p align="center"><sub><b>Gambar 10.1</b> Kegagalan pertama yang terlihat menentukan pemeriksaan meter, skala, jaringan, situs web, LoRa, atau proses build.</sub></p>


<a id="diagnostic-console"></a>

### Konsol diagnostik dan default serial

<p align="center"><img src="../assets/diagnostic-flow.svg" alt="Alur perintah diagnostik dan bukti dari dasbor, melalui antrean, ke UART di core 1." width="920"></p>
<p align="center"><sub><b>Gambar 10.2</b> Permintaan diagnostik baca-saja memakai pemilik UART yang sama, dan percobaan diagnostik aktif tidak masuk ke catatan produksi.</sub></p>


Mulai dari model terpasang dan setelan serial tersimpan. Gunakan konsol untuk membandingkan register
yang diketahui dengan tampilan meter, memeriksa timeout, atau menangkap byte dari request yang gagal.
Untuk scan read-only yang lebih luas atau menyimpan nama instalasi, buka
[Pencarian meter](#meter-discovery). Contoh di bawah memakai register Fort.
[Profil meter](REFERENCE.md#meter-profiles) · [Peta Habuer](REFERENCE.md#habuer)

Firmware 4.2.0-rc.13 memakai source FortMeter/ModbusMaster yang sama untuk pembacaan normal, probe
scanner dan sketch mandiri. Konsol menguji jalur pembacaan yang benar-benar dipakai aplikasi, dengan
default manual pada TX GPIO42, RX GPIO40, dan arah GPIO41, timeout 2000 ms, settling driver/receiver 100
µs dan jarak request 200 ms.

Konsol web juga menampilkan setting sesi serta counter bukti, dengan kontrol register dan setting uji
terstruktur. Preset float primer menyiapkan perintah `primary` yang sama dengan sketch mandiri.
Lihat [peta API](#integration-map) dan [langkah koneksi](#reach-the-application) untuk integrasi dashboard.

<a id="first-run-at-the-panel"></a>

### Langkah awal di panel

Masukkan setiap contoh melalui **Input perintah + Jalankan perintah** di web, satu perintah per pengiriman.

1. Hubungkan HP ke **Midea Engineering-XXXXXXXXXXXX**, password **betahdijre12345**, lalu buka **http://192.168.4.1** dan pastikan footer Firmware 4.2.0-rc.13. Samakan ID/baud/parity dengan menu CONi Fort dan pilih Manual direction untuk rangkaian DE-/RE terkonfirmasi.
2. Buka **Diagnostic console**, ketik `status` pada **Command input web**, lalu pilih **Run command**. Periksa ID, format, direction serta timing yang tercetak sebelum memulai tes. Baris ini merupakan input perangkat, bukan pesan ke chat dukungan.
3. Ketik `intermediate` sebagai perintah baru dan pilih Run command untuk mengirim contoh arus fasa A pada `0x0058`, dua register. Pada ID 1, TX harus `01 03 00 58 00 02 45 D8`. Output memuat RX mentah dan status ModbusMaster.
4. Masukkan `diagnose` secara terpisah jika memerlukan catatan lebih luas. Tes mengamati RX pasif tiga detik, mencoba probe dan melanjutkan plan register mentah, termasuk energi/rasio ketika decode aktif. Alamat pertama yang diam tidak menghentikan seluruh plan.
5. Tunggu `[REPORT_END]` pada **Device diagnostic output**, lalu pilih **Download output**. Simpan TXT tersebut dan salin OUTPUT atau filenya ke chat jika meminta analisis. Jangan masukkan label log kembali ke Command input.
6. Pilih **Resume measurement** setelah selesai dan pastikan peringatan maintenance hilang sebelum meninggalkan panel.

Tes UART aktif menghentikan sementara sampling RTC/interval serta memutus kontinuitas interval berjalan,
sementara interval lengkap tetap dipertahankan. Setting dan nilai uji berada di RAM. Menutup panel atau
browser tidak melanjutkan pencatatan, sehingga buka kembali dashboard untuk memeriksa sesi yang masih
aktif. `status`, `report`, `help`, `compare` dan `plan show` dapat membaca informasi tanpa memasuki
maintenance.

<a id="read-the-transaction-result"></a>

### Arti hasil transaksi

| Output | Makna dan tindak lanjut |
| --- | --- |
| `0x00 OK` dan `[VALID_RESPONSE]` | ID, FC03, count, panjang serta CRC sah, bandingkan nilai dengan halaman Fort yang sesuai. |
| `0x01` sampai `0x04` dan `[COMM_VALID_EXCEPTION]` | Exception cocok dan CRC terverifikasi, tetapi data yang diminta tidak dibaca, periksa alamat/count serta dukungan register. |
| `0xE0 WRONG_SLAVE_ID` | Prefix memakai ID lain atau rusak, periksa HEX tanpa menganggapnya balasan Fort. |
| `0xE1 WRONG_FUNCTION` | Fungsi yang diterima berbeda dari FC03/exception terkait. |
| `0xE2 RESPONSE_TIMEOUT` | Respons lengkap tidak tiba dalam deadline, termasuk kemungkinan RX parsial. |
| `0xE3 CRC_ERROR` | Integritas respons gagal, termasuk CRC exception. |
| `0xE4 ABORTED` | Stop/Resume memutus penantian tanpa menerima nilai baru. |
| `0xE5 LOCAL_UART_ERROR` | Driver lokal atau penulisan byte gagal sehingga jalur eksternal belum dapat dinilai. |
| `0xE6 INVALID_FRAME_LENGTH_OR_ECHO` | Bentuk respons tidak sesuai atau request dipantulkan persis, tidak ada byte yang dihapus agar tampak sah. |
| `0xE7 RX_OVERFLOW` | Input melewati batas penerimaan/capture dan ditolak. |

RX, CRC gagal dan BREAK merupakan observasi jalur UART lokal, bukan bukti mandiri bahwa Fort membalas
atau modul sehat. Ketika A/B dilepas, aktivitas yang diterima berasal dari rangkaian yang masih
terhubung. Sebaliknya, slave boleh diam sebelum diminta, sehingga tes pasif yang sunyi tidak membuktikan
komponen rusak. Log mempertahankan ketidakpastian tersebut agar kesimpulan tidak melampaui bukti.

<a id="choose-a-bounded-test"></a>

### Pilih tes terbatas

Masukkan **satu baris setiap kali di Command input web dan klik Run command untuk baris tersebut**.
Alamat memakai PDU heksadesimal dan jumlah memakai register 16-bit, tanpa konversi offset 40001.

| Tujuan | Perintah |
| --- | --- |
| Contoh arus manual | `probe 0058 2`, lalu `intermediate` |
| Tegangan, daya atau frekuensi langsung | `reg 0042 2`, `reg 006A 2`, `reg 0080 1` |
| Counter sekunder | `reg 0082 2` |
| Dua kandidat urutan float primer | `primary` |
| RX tanpa TX | `listen 5` |
| Observasi TTL dengan pull lemah | `rxcheck` |
| Bukti tersimpan tanpa request baru | `report` |
| Hentikan tes serta antrean lama | `x` atau Stop test |
| Pulihkan koneksi dan pencatatan | `resume` atau Resume measurement |

Parameter runtime mencakup `id 1`, `baud 9600`, `parity N`, `pins 40 42` (RX, TX), `direction manual`,
`settle 100`, `gap 200`, `timeout 2000` serta `interval 2000`. `direction auto` hanya untuk rangkaian
yang memang mengendalikan arah otomatis, bukan pengganti kabel DE-/RE pada transceiver manual. Pin arah
tidak dapat dipakai sebagai pin UART selama mode manual aktif.

Plan raw menggunakan `plan clear`, maksimal delapan `plan add ADDRESS WORDS`, dan `plan show`. Profil
energi uji dapat diubah melalui `energy 0082`, `ratios 002C`, `scale 0.001`, `order normal/swap` dan
`decode on/off`, tetapi seluruh perubahan itu hanya berlaku di sesi RAM. Perbedaan panjang pada tabel
manual dapat diaudit dengan satu/dua/tiga word. Float primer tidak otomatis dianggap integer sekunder
hanya karena salah satu hasil terlihat masuk akal.

<a id="search-connection-settings"></a>

### Cari setting koneksi

Masukkan setiap contoh melalui **Input perintah + Jalankan perintah** di web, satu perintah per pengiriman.

Scanner produksi memakai baud/parity/direction tersimpan serta rentang ID terpilih, dengan `0x0058/2`
sebagai probe awal. Respons data atau exception sah diulang sebelum ditawarkan. Apply result menyimpan
setting pembaca, sedangkan energi/rasio tetap diperiksa oleh akuisisi normal. Discovery tidak
mengautentikasi model meter atau memverifikasi skala fisik.

Dengan timeout dua detik, 16 ID yang diam membutuhkan sekitar 35 detik termasuk jeda request. Matriks
1 sampai 247 dan 18 format dapat mencapai sekitar tiga jam, sehingga mulai dari setting CONi yang diketahui
atau rentang kecil. Daftar konsol dapat dipersempit lewat `range 1 16`, `scanmode current`,
`bauds 9600 19200`, `parities NE` dan `scan`. Perintah `x` diproses selama penantian. Scanner produksi
dan tes aktif konsol tidak memiliki UART bersamaan.

<a id="follow-the-meter-pipeline"></a>

### Menjalankan pipeline meter dari web

1. Di **Koneksi meter**, samakan model, alamat, dan format serial dengan meter. Gunakan **Arah manual** untuk rangkaian GPIO41 Rev.5. Mulai dari scan sempit pada ID yang diketahui. Probe Fort memakai FC03 di `0x0058` dengan dua word. Kandidat harus memberikan dua balasan data atau exception dengan CRC sah. Penerimaan angka energi diperiksa terpisah oleh profil yang dipilih. [Profil listrik](REFERENCE.md#meter-profiles) · [Pencarian meter](#meter-discovery)
2. Buka **Konsol diagnostik** untuk melihat setelan UART, respons, dan kesalahan. Untuk membaca register, masukkan alamat PDU heksadesimal dan satu sampai tiga word di **Baca register langsung**, lalu pilih **Baca word mentah**. Preset **Float primer** menyiapkan `primary` di **Input perintah** web. Pilih **Jalankan perintah** untuk membandingkan ABCD dan CDAB.
3. Jalankan perintah yang didukung melalui **Input perintah + Jalankan perintah** di web. Pemeriksaan `status`, `report`, dan `help` membiarkan pencatatan berjalan. Pembacaan mentah atau perubahan setelan uji memulai maintenance dan memutus kontinuitas interval. **Hentikan tes** menghentikan pekerjaan. **Lanjutkan pengukuran** memulihkan setelan dan pin produksi. Unduh hasil sebelum keluar dan salin **OUTPUT** ke chat bantuan jika perlu. [Daftar perintah dan resep lapangan](#diagnostic-console)

<a id="live-communication-and-process-monitor"></a>

### Aliran komunikasi dan monitor proses

Tampilan komunikasi mengikuti TX yang diantrekan dan selesai, byte RX pertama, serta hasil transaksi.
Ring berisi 32 event dan memperlihatkan celah urutan. Event ini berasal dari pengamatan perangkat lunak.
Lihat [diagram komunikasi](#reading-the-communication-diagram) untuk memahami tempo replay dan timestamp
aktual.

Monitor proses pada Perangkat & arsip menampilkan sampel non-idle core, heap, state/priority task dan
stack high-water. Panel rinci hanya polling ketika terbuka. Nilai stack merupakan minimum historis dan
persentase tick bukan profiler instruksi. Gunakan untuk memeriksa headroom sebelum menguji beban serta
ketahanan pada perangkat fisik.

<a id="reading-the-communication-diagram"></a>

### Membaca diagram komunikasi

Buka **Aktivitas RS485** untuk melihat UART1, transceiver, dan meter. TX bergerak ke meter. Frame RX
yang tertangkap bergerak kembali, dengan warna jingga untuk frame yang gagal validasi. Timeout hanya
menampilkan request. Label DE dan /RE menunjukkan arah terakhir yang tercatat dari perangkat lunak. Ring
menyimpan 32 event dengan timestamp perangkat.

Browser membaca hingga delapan event per halaman setiap 500 ms. Permintaan dipercepat jika masih ada
antrean dan diulang setelah 1,2 detik jika gagal. Gagal mengambil event menunjukkan masalah pada jalur
browser ke perangkat. Gunakan tangkapan mentah untuk memeriksa bus.

Replay memperlambat satu transaksi menjadi sekitar 3,2 detik dan menunggu hingga selesai sebelum
menampilkan transaksi tertunda terbaru. Selisih timestamp asli terlihat di bawah replay. Riwayat awal,
celah urutan, dan balasan tanpa request tidak memulai replay. Pengaturan reduced motion menghentikan
replay dan animasi angka.

<a id="serial-monitor-alternative-in-the-main-firmware"></a>

### Alternatif Serial Monitor pada firmware utama

Buka **Serial Monitor Arduino IDE/PlatformIO pada 115200 baud, Newline**. Ketik `debug` di
**INPUT Serial Monitor**, tekan Enter/Send, lalu masukkan `status` dan `intermediate` sebagai baris
terpisah. `x` menghentikan tes dan `resume` memulihkan pengukuran. OUTPUT dapat disalin ke chat
dukungan, sedangkan log web tetap bisa diunduh tanpa USB.

<a id="paired-physical-observations"></a>

### Perbandingan fisik berpasangan

Masukkan setiap contoh melalui **Input perintah + Jalankan perintah** di web, satu perintah per pengiriman.

`check connected`, `check isolated` dan `compare` menyimpan capture berlabel operator dengan pemeriksaan
konfigurasi serta completion. Gunakan label tersebut hanya ketika A/B benar-benar diubah secara fisik di
modul antara dua capture. Menjalankan kedua perintah pada koneksi yang sama bukan deteksi kabel
otomatis. [Delapan resep lapangan](#choose-the-test-by-the-observation) menyediakan variasi terbatas
untuk RX pasif, format, map mentah dan urutan word.

[Diagnostik referensi Habuer](REFERENCE.md#habuer) memakai konsol dan transport yang sama. Pilih profil
sebelum membaca atau melakukan scan.

ADL400 memakai counter total hasil scan pengguna dan menyediakan report sekali jalan `adl400`.
[ADL400](REFERENCE.md#acrel-adl400).

<a id="meter-discovery"></a>

### Meter Lab dan perangkat tersimpan

<p align="center"><img src="../assets/meter-discovery.svg" alt="Rencana probe, sweep serial, dan bukti balasan untuk memverifikasi konfigurasi meter." width="920"></p>
<p align="center"><sub><b>Gambar 10.3</b> Survei baca-saja dengan batas yang jelas memberi bukti komunikasi untuk pemilihan profil secara eksplisit setelahnya.</sub></p>


Gunakan pencarian untuk menemukan alamat RS485 yang membalas FC03 read-only atau menyimpan nama
instalasi di flash. Pilih profil produksi setelah memastikan model yang terpasang dan membandingkan
hasil pembacaan. Balasan sah memberi bukti alamat dan koneksi. Arti register dan satuan mengikuti
profil. [Spesifikasi Modbus bagian 6.3](https://modbus.org/docs/Modbus_Application_Protocol_V1_1b3.pdf)

<a id="run-a-survey-from-the-esp32-website"></a>

### Langkah melalui website ESP32

Buka **Meter setup → Pencarian meter dan perangkat tersimpan**. Form koneksi meter tetap digunakan untuk
profil produksi yang diketahui. Membuka panel atau mengunduh laporan tidak menjeda pembacaan.
**Mulai pencarian** adalah maintenance aktif yang memutus kontinuitas interval sampai pembaca tersimpan
dipulihkan.

1. Mulai dengan ID meter yang diketahui atau rentang kecil. **Format tersimpan** memakai baud, parity dan satu stop bit dari konfigurasi produksi. Kontrol arah mengikuti pilihan manual/otomatis yang tersimpan, dengan rangkaian manual GPIO42/40/41 (TX/RX/DIR) tetap sebagai default instalasi.
2. Periksa **Plan probe FC03**. Formatnya `HEX:WORDS` yang dipisahkan koma, memakai offset PDU heksadesimal tanpa penambahan 40001. Plan awal memuat query kontak serta energi semua profil bawaan, dengan query rasio hanya jika dibutuhkan. Delapan query mencakup Fort, Acrel dan Habuer. Seluruh plan dapat diganti mengikuti manual lain, misalnya `0000:1,0100:2,0102:2`. Maksimal delapan query unik dengan satu sampai tiga register ditampung oleh buffer tetap.
3. Pilih batas respons 150 sampai 3000 ms. Nilai awal 350 ms hanya untuk survey, sedangkan produksi mempertahankan timeout 2000 ms dan jarak request 200 ms. Naikkan timeout bila manual menyebut respons lebih lambat. Probe pertama yang diam tidak menghentikan probe berikutnya.
4. Pilih **Mulai pencarian**. Respons data atau exception yang sah dikonfirmasi dengan request kedua. Seluruh plan kandidat diselesaikan sebelum temuan ditampilkan, lalu pencarian berlanjut ke kandidat lain. Empat temuan lengkap dapat ditampung di RAM sebelum scan berhenti dan pembaca produksi kembali.
5. Jika temuan yang dibutuhkan sudah muncul, pilih **Hentikan pencarian** tanpa menunggu seluruh rentang. Temuan lengkap tetap tersedia. Kandidat yang belum selesai hanya dipertahankan sebagai catatan investigasi pada laporan dan belum dapat disimpan sebagai meter terkonfirmasi.
6. Periksa frame lalu isi **Nama instalasi**, **Model menurut operator** dan **Catatan pengembangan**. Gunakan **Belum diketahui / observasi saja** ketika identitas atau arti register belum jelas, lalu pilih **Simpan temuan ke flash**. Penyimpanan bukti tidak mengganti koneksi produksi.
7. Untuk memakai meter yang didukung, kaitkan dengan profil profil produksi yang sesuai dengan meter dan konfirmasikan pemeriksaan manual, rasio trafo serta LCD energi impor. **Gunakan untuk pengukuran** hanya aktif ketika query kontak/energi profil serta query rasio yang diperlukan masing-masing mendapat dua respons data sah, baud sesuai batas profil dan format memakai satu stop bit. Temuan yang hanya berupa exception belum memenuhi pemeriksaan tersebut.
8. Pilih **Unduh laporan pengembangan** sebelum memulai survey baru. Run baru mengganti temuan RAM yang belum disimpan, sedangkan record bernama tetap berada di flash. Laporan JSON mencakup record tersimpan serta kandidat terakhir yang gagal atau belum selesai. Simpan salinan di komputer untuk pengembangan driver.

Registry menyediakan empat record. Ekspor record tidak aktif sebelum menghapusnya untuk memberi ruang.
Record aktif tidak boleh dihapus. Memilih instalasi lain tetap memutus kontinuitas meskipun baud, ID dan
profilnya sama, lalu checkpoint berikutnya menyimpan ID instalasi yang berbeda.

<a id="search-bounds-and-interpretation"></a>

### Batas pencarian dan interpretasi

Matrix mencakup 1200, 2400, 4800, 9600, 19200, 38400, 57600 dan 115200 baud, dikombinasikan dengan N/E/O
serta satu/dua stop bit. ID tersimpan diprioritaskan. Format tersimpan hanya mencoba konfigurasi serial
produksi. Pencarian matrix yang luas tanpa respons dapat memerlukan beberapa jam karena setiap query
memiliki deadline serta jeda bus. Progress menghitung slot query yang selesai, sedangkan counter request
mencakup konfirmasi serta percobaan yang ditolak secara lokal. Angka tersebut bukan hitungan paket yang
diukur langsung pada kabel.

Seluruh transaksi tetap FC03. Ini adalah scanner generik untuk perangkat Modbus RTU yang kompatibel
dengan FC03, bukan klaim dapat mengenali setiap protokol power meter. Perangkat yang membutuhkan FC04,
handshake vendor, baud lain atau framing yang belum didukung dapat tetap diam. Sistem tidak memakai FC43
device identification, tidak mereset perangkat dan tidak menulis konfigurasi meter. Exception sah
mengonfirmasi adanya balasan, sedangkan timeout saja tidak membedakan modul terlepas dari meter yang
diam atau setting serial yang berbeda.

Transport memeriksa ID, fungsi, byte count, panjang dan CRC. Echo request, byte tambahan serta overflow
ditolak tanpa menghapus prefix agar terlihat sebagai respons. Discovery memakai hasil validasi yang
sama, bukan parser penerimaan baru. Input invalid yang terlalu panjang ditampung maksimal 16 byte per
balasan dan diberi penanda terpotong pada laporan.

Petunjuk kecocokan alamat berarti query arus, energi dan rasio suatu profil mendapat data. Petunjuk itu
belum membuktikan identitas atau satuan. Website menampilkan word U16, interpretasi U32/I32 serta
kandidat float normal/swapped untuk dua word pertama. Semua merupakan interpretasi tanpa skala untuk
developer dan tidak masuk ke tracker checkpoint. Respons pertama serta konfirmasi disimpan agar
perubahan nilai atau perbedaan data/exception tetap terlihat.

Durasi percobaan mencakup jeda request, waktu driver dan pemrosesan respons, sehingga bukan latensi
propagasi RS485 yang presisi. Laporan menyimpan identitas boot/run, elapsed time monotonik serta
referensi RTC satu detik jika tersedia. Referensi RTC diambil oleh task sebelum probe terakhir, bukan
timestamp atomik setiap register. Laporan tidak mengukur tegangan A/B atau memastikan kesehatan
transceiver eksternal.

<a id="named-records-and-flash-recovery"></a>

### Record bernama dan pemulihan flash

Setiap record berisi ID 16-bit yang tetap, nama/model/catatan operator, kaitan profil, flag verifikasi,
format serial, arah serta bukti probe. Nama maksimal 31 karakter ASCII yang dapat dicetak, model 39 dan
catatan 63. Nama kosong atau berisi karakter kontrol ditolak. Identitas model merupakan pernyataan
operator yang terpisah dari pengamatan mentah. Penyimpanan ulang temuan yang sama dengan isian identik
tidak mengalokasikan ID atau menulis flash lagi.

Registry dikodekan secara eksplisit dengan versi serta CRC16 ke dua bank NVS bergantian, `meters_a` dan
`meters_b`. Bank baru dibaca kembali dan dibandingkan sebelum mengganti registry yang sedang digunakan.
Saat boot, generasi sah terbaru dipilih dan bank lain tetap menjadi cadangan. Jika keduanya invalid,
data dipertahankan untuk investigasi dan penulisan baru diblokir. Tidak ada reset registry, format atau
erase otomatis. Penyimpanan ini terpisah dari arsip checkpoint LittleFS.

Record `meter_seq` dengan CRC mencadangkan ID berikutnya sebelum bank registry ditulis. Pemulihan ke
bank lama tidak dapat memakai ulang ID dari bank baru yang hilang. Kegagalan write dapat meninggalkan
nomor yang terlewat dan hal tersebut disengaja. ID tidak diputar kembali secara diam-diam. Ketika ruang
ID 16-bit habis, pembuatan record baru berhenti sementara record serta ekspor yang ada tetap dapat
dibaca.

Konfigurasi produksi memakai record eksplisit 16 byte yang mencakup ID tersimpan serta CRC. Format
v1/v2/v2.5 dibaca dan dimigrasikan tanpa mengubah arti profil Fort/Acrel. Jika ID aktif tidak lagi
merujuk ke record yang kompatibel setelah pemulihan, sistem melaporkan kebutuhan pemeriksaan konfigurasi
dan tidak mengaitkan pengukuran ke instalasi lain secara diam-diam.

Schema checkpoint 3 memakai 42 byte per baris dan 446 byte per hari. Schema 1/2 tetap dibaca pada ukuran
426 byte dengan ID meter nol karena dibuat sebelum inventory bernama. Baris yang sudah selesai
dipertahankan. Selisih membandingkan ID meter, profil, setting serial, rasio serta generasi kontinuitas.
CSV menambahkan `saved_meter_id` dan tabel menampilkan ID di samping profil. Penghapusan registry tidak
menghapus ID historis checkpoint, tetapi label manusianya tidak lagi tersedia dalam registry empat
record, sehingga unduh laporan sebelum menghapus record.

<a id="standalone-arduino-investigation"></a>

### Diagnostik Arduino mandiri

Lokasi [FortSerialDebug](#install-fortserialdebug) dipertahankan agar kompatibel. Controller discovery
serta transport sama dengan firmware utama, tetapi sketch mandiri tidak menulis NVS atau filesystem.
Buka **Arduino IDE Serial Monitor**, pilih **115200 baud** dan **Newline**. Ketik satu baris berikut
pada Serial Monitor **INPUT**, lalu tekan **Enter/Send** untuk baris itu:

```text
range 1 16
scanmode current
timeout 350
discoverplan 0000:1,0058:2,0064:1,0082:2,000A:2,002C:3,008D:2
discover
discoveryreport
```

Gunakan `x` atau `stop` pada Serial Monitor INPUT untuk membatalkan, lalu jalankan `discoveryreport`
lagi. `scanmode matrix` mengaktifkan matrix lengkap. `stops 1` atau `stops 2` mengubah format trial saat
ini. Pemeriksaan `reg HEX WORDS` dapat dilakukan setelah baud, ID dan parity yang diinginkan dipilih.
Semua masih merupakan trial dan belum menentukan konversi energi produksi.

Perintah yang sama dapat diketik satu per satu pada website
**Diagnostic console → Command input → Run command**. Discovery aktif dari konsol memutus kontinuitas,
sedangkan **Resume measurement** memulihkan konfigurasi produksi. Penyimpanan inventory bernama
dilakukan pada panel discovery website, bukan INO mandiri. `status`, `report` dan `discoveryreport`
membaca keadaan yang ada tanpa memulai maintenance. Salin hasil **OUTPUT** atau laporan unduhan ke chat
dukungan jika membutuhkan analisis. Label output tidak diketik kembali sebagai perintah.

<a id="discovery-modules-and-verification"></a>

### Modul dan verifikasi

[SerialSweep.h](../../firmware/lib/FortMeter/src/SerialSweep.h) mengatur kandidat serta batas serial.
[MeterDiscovery.h](../../firmware/lib/FortMeter/src/MeterDiscovery.h) mengatur plan, konfirmasi, bukti
tetap serta lifecycle. FortTransport/ModbusMaster tetap menangani transaksi dan validasi.
[meter_registry.h](../../firmware/include/meter_registry.h) mengatur codec, sedangkan
[meter_registry_store.h](../../firmware/include/meter_registry_store.h) menangani dua bank serta
pencadangan ID. [meter_lab_web.cpp](../../firmware/src/meter_lab_web.cpp) menangani parsing HTTP dan
serialisasi laporan melalui callback tanpa akses UART atau Preferences langsung.
[meter_config.h](../../firmware/include/meter_config.h) memusatkan kesetaraan serta migrasi setting.

Core 1 memiliki discovery, mutasi registry serta penulisan flash. Core 0 menerima salinan queue,
melayani laporan dan mengirim request terbatas. Stop memakai token run atomik terpisah yang diperiksa
oleh service transport, sehingga tidak menunggu di belakang antrean setting. Run atau revisi mode yang
sudah berubah tidak dapat menyimpan temuan dari survey baru. Scanner profil biasa menghapus hasil lama
setelah konfigurasi manual diganti dan perintah rasio Acrel memakai batas dua word yang benar.

Tes native memakai ModbusMaster serta INO aktual untuk probe awal diam, exception, batas empat temuan,
Stop, framing, CRC record, migrasi, kegagalan/pemulihan bank serta pencadangan ID saat bank baru hilang.
Browser memakai gzip aktual dengan API simulasi untuk nama, save/reload, aktivasi, larangan hapus record
aktif, ekspor, pelestarian tampilan ketika payload rusak, Stop prioritas, bahasa dan layout HP.
Pemutusan daya NVS fisik, sisa stack, radio serta kesesuaian dengan meter aktual tetap memerlukan
penerimaan lapangan. Tes software tidak dinyatakan sebagai hasil hardware.

Rencana default versi 3.1 memuat delapan query kontak, energi dan rasio dari katalog Fort, Acrel serta
Habuer. Habuer tidak memerlukan query rasio. Penerimaan penuh empat parameter Habuer tetap diperiksa
saat akuisisi, terpisah dari bukti komunikasi pada discovery. Lihat
[Integrasi Habuer](REFERENCE.md#habuer).

ACR dan APM memakai plan awal khusus dua query pada web atau setelah perintah profil diagnostik yang
sesuai. Default universal delapan query mempertahankan signature tiga profil sebelumnya. Lihat
[commissioning ACR/APM](REFERENCE.md#acrel-acr-and-apm).

<a id="install-fortserialdebug"></a>

### Memasang dan menjalankan FortSerialDebug

Pada Arduino IDE, pasang **FortMeter-library-v4.2.0-rc.13.zip** melalui
**Sketch → Include Library → Add .ZIP Library**, kemudian buka `FortSerialDebug.ino`. ZIP menyertakan
ModbusMaster 2.0.1+fort.1 dengan hook layanan runtime. Memasang ModbusMaster stok saja belum menyediakan
hook tersebut. Dari checkout source, salin seluruh [folder FortMeter](../../firmware/lib/FortMeter) ke
folder `libraries` pada Sketchbook yang dipilih di Preferences.

Pilih board ESP32-S3 dengan flash 8 MB, PSRAM dan USB CDC On Boot dinonaktifkan dan gunakan Arduino ESP32
3.3.11. Alternatif PlatformIO dijalankan dari **terminal komputer pada root repository** dengan
`pio run -d examples/FortSerialDebug`, atau tambahkan `-t upload`. Library lokal ditemukan otomatis.
Build React tidak diperlukan untuk menjalankan sketch ini.

Sketch memakai GPIO42 TX, GPIO40 RX, dan GPIO41 arah, dengan settling 100 µs pada setiap perpindahan
arah, jeda request 200 ms, dan batas tunggu respons dua detik. Untuk memeriksa Habuer, ketik `profile
habuer` di INPUT Arduino IDE Serial Monitor pada 115200 baud dengan Newline, lalu tekan Enter/Send.
Gunakan `read` untuk empat pembacaan wajib atau `deeper` untuk parameter mentah dan konversi. Untuk
ADL400, masukkan `profile acrel-adl400` dengan cara yang sama dan periksa ID meter. Resep memakai Fort
sampai Anda memilih profil lain. Salin OUTPUT yang dihasilkan ke chat bantuan bila meminta analisis.

<a id="sketch-wiring-and-timing"></a>

### Wiring dan timing pada sketch

<p align="center"><img src="../assets/rtu-timing.svg" alt="Byte permintaan energi Fort dan urutan perubahan arah RS485." width="920"></p>
<p align="center"><sub><b>Gambar 10.4</b> Permintaan FC03 delapan byte dikirim saat driver aktif, kemudian stasiun menunggu balasan hingga batas waktu.</sub></p>


Untuk perintah dan baris selain komentar pada file resep, gunakan
**INPUT Arduino IDE Serial Monitor di 115200 baud dengan Newline**, lalu tekan **Enter/Send** untuk
setiap baris. Pada firmware utama, gunakan **Input perintah + Jalankan perintah** di web. Salin
**OUTPUT** diagnostik ke chat bantuan bila meminta analisis.

TX GPIO42 menuju DI, RX GPIO40 menerima dari RO, dan GPIO41 terhubung ke DE serta /RE yang disatukan.
Catu/GND modul kompatibel berbagi rangkaian tegangan rendah dengan ESP32. A menuju Fort 58/A dan B
menuju 59/B, sedangkan 70/COM bukan ground RS485. `direction auto` hanya dipakai untuk modul yang memang
mengendalikan arah otomatis dan tidak memakai kabel GPIO41.

<a id="sketch-console-input"></a>

### Memasukkan perintah pada INPUT Serial Monitor

Buka **Serial Monitor Arduino IDE pada 115200 baud, Newline**. Ketik `status` di
**INPUT Serial Monitor**, tekan Enter/Send, lalu baca **OUTPUT** yang muncul. Setelah itu ketik
`intermediate` dan Enter/Send untuk mencoba contoh arus pada manual, 0x0058/dua word. Perintah tersebut
diketik pada konsol perangkat, bukan dikirim ke chat dukungan.

Untuk tes lebih luas, masukkan `diagnose` sebagai baris berikutnya dan tunggu `[REPORT_END]`. Jika
meminta analisis, salin OUTPUT dari `[REPORT_BEGIN]` beserta setting/TX/RX sebelumnya ke chat. Jangan
mengetik label OUTPUT kembali sebagai perintah. Pada firmware utama, tujuan yang sesuai adalah
**Command input web + Run command**, satu baris setiap klik setelah membuka Diagnostic console.

<a id="choose-the-test-by-the-observation"></a>

### Pilih pengujian berdasarkan hasil

Untuk perintah dan baris selain komentar pada file resep, gunakan
**INPUT Arduino IDE Serial Monitor di 115200 baud dengan Newline**, lalu tekan **Enter/Send** untuk
setiap baris. Pada firmware utama, gunakan **Input perintah + Jalankan perintah** di web. Salin
**OUTPUT** diagnostik ke chat bantuan bila meminta analisis.

| Tujuan atau observasi | Resep |
| --- | --- |
| Aktivitas RX tanpa request | [01 RX pasif](../../examples/FortSerialDebug/cases/01-passive-rx.txt) |
| Echo persis atau tidak ada respons sah | [02 echo/respons](../../examples/FortSerialDebug/cases/02-echo-or-no-reply.txt) |
| Rentang ID/format terbatas | [03 matriks serial](../../examples/FortSerialDebug/cases/03-serial-matrix.txt) |
| Bedakan exception sah dari data terbaca | [04 exception register](../../examples/FortSerialDebug/cases/04-register-exception.txt) |
| Audit panjang register tanpa menganggapnya energi | [05 map mentah](../../examples/FortSerialDebug/cases/05-raw-map-audit.txt) |
| Decode counter sekunder dengan CT/PT eksplisit | [06 kWh terkonfigurasi](../../examples/FortSerialDebug/cases/06-configured-kwh.txt) |
| Bandingkan budget timeout | [07 perbandingan timeout](../../examples/FortSerialDebug/cases/07-timeout-comparison.txt) |
| Bandingkan urutan word integer | [08 urutan word](../../examples/FortSerialDebug/cases/08-word-order-comparison.txt) |

Komentar resep membedakan tujuan INPUT dan OUTPUT. Pada Serial Monitor, ketik/tempel baris non-komentar
lalu biarkan tes selesai. Antrean dapat menahan enam belas baris dan `x` memutus penantian sekaligus
membatalkan antrean lama. Pada web, masukkan satu baris non-komentar setiap Run command karena paste
multi-baris ditolak agar eksekusi tidak ambigu.

Pada sketch mandiri, x menghentikan pekerjaan sambil mempertahankan setting uji dan resume memulihkan
default startup. Pada firmware utama, Resume measurement mengembalikan koneksi produksi tersimpan.

<a id="sketch-runtime-reference"></a>

### Referensi runtime sketch

Untuk perintah dan baris selain komentar pada file resep, gunakan
**INPUT Arduino IDE Serial Monitor di 115200 baud dengan Newline**, lalu tekan **Enter/Send** untuk
setiap baris. Pada firmware utama, gunakan **Input perintah + Jalankan perintah** di web. Salin
**OUTPUT** diagnostik ke chat bantuan bila meminta analisis.

| Parameter atau aksi | Contoh dan arti |
| --- | --- |
| Link | `id 1`, `baud 9600`, `parity N`, `pins 40 42` (RX lalu TX) |
| Arah dan settling | `direction manual`, `settle 100`, `gap 200`, satuan µs lalu ms |
| Timing | `timeout 2000`, `interval 2000`, milidetik |
| Probe kontak | `probe 0058 2`, lalu `intermediate` |
| Word mentah | `reg 0082 2`, alamat berupa PDU heksadesimal |
| Float primer | `primary`, mencetak kandidat ABCD/CDAB tanpa memilih |
| Plan mentah | `plan clear`, `plan add 0080 1`, `plan show`, maksimal delapan query |
| Profil energi | `energy 0082`, `ratios 002C`, `scale 0.001`, `order normal/swap`, `decode on/off` |
| Discovery | `range 1 16`, `scanmode current/matrix`, `bauds 9600 19200`, `parities NE`, `scan` |
| Bukti pasif | `listen 5`, `rxcheck`, `report`, `stats clear` |
| Capture berlabel operator | `check connected`, ubah A/B fisik, `check isolated`, `compare` |
| Baca berulang dan stop | `read`, `poll`, `x`, `resume` |

Input invalid tidak mengganti konfigurasi yang sedang berlaku, dan pin arah tidak boleh dipakai sebagai
pin UART pada mode manual. Matriks 4.446 kandidat bertimeout dua detik dapat mencapai tiga jam,
sedangkan resep 03 sengaja memakai timeout/rentang lebih kecil. Mulai dari setting meter yang diketahui
sebelum memperluas pencarian.

<a id="sketch-read-the-result"></a>

### Arti log dan langkah lanjut

`0x00` memerlukan ID/fungsi/count/panjang/CRC sesuai. Exception diverifikasi CRC secara terpisah dan
tidak menghasilkan kWh. `0xE0` sampai `0xE3` mengikuti arti ModbusMaster untuk ID salah, fungsi salah, timeout
dan CRC. Integrasi menambah abort, I/O lokal, bentuk dan overflow pada 0xE4 sampai 0xE7. Rincian tindak lanjut
ada di [panduan utama](#read-the-transaction-result).

UART diam tidak menentukan modul hilang, tanpa daya atau rusak. Saat A/B dilepas, RX lokal bukan respons
Fort meskipun request berulang menghasilkan pola berulang. `rxcheck` hanya mengamati pull lemah,
sedangkan capture berpasangan membutuhkan perubahan fisik nyata serta setting/completion yang cocok.
Hasil transport sah tetap perlu dibandingkan dengan halaman Fort yang tepat sebelum menerima skala atau
word order.

<a id="sketch-verification"></a>

### Batas dan verifikasi

Suite host mengompilasi INO ini dengan source ModbusMaster yang disertakan serta menjalankan semua
resep. PlatformIO juga mengompilasi library yang sama untuk Heltec. Tes tersebut memeriksa perilaku
software, bukan level sinyal, waveform DE-/RE ataupun kesesuaian display meter. Catat penerimaan
fisiknya melalui [COMMISSIONING](#commissioning-evidence).

Untuk ACR/APM, ketik `profile acrel-acr` atau `profile acrel-apm` pada
**Arduino IDE Serial Monitor INPUT, 115200 baud, Newline, lalu Enter/Send**. Hasil `read` adalah
kandidat RAM. [Commissioning ACR/APM](REFERENCE.md#acrel-acr-and-apm) menjelaskan perbedaan manual dan
verifikasi dari web firmware utama.

Ketik `adl400` pada **Arduino IDE Serial Monitor INPUT, 115200/Newline + Enter/Send**, atau
**web Command input + Run command**, setelah memilih `profile acrel-adl400` dan slave ID terpasang.
[ADL400](REFERENCE.md#acrel-adl400).

<a id="crash-diagnosis"></a>

### Mendiagnosis restart yang tidak terduga

Panduan ini menjelaskan cara mengetahui penyebab stasiun melakukan restart tanpa kabel serial terpasang.
Mulai 4.2.0-rc.4 firmware menyimpan tiga bukti yang bertahan setelah restart: alasan reset ESP-IDF pada
boot saat ini, riwayat boot singkat di NVS, dan core dump ESP-IDF yang ditulis SDK ke partisi flash
`coredump` (`0x7F0000`, 64 KiB) ketika CPU mengalami panic.

<a id="what-each-reset-reason-means"></a>

### Arti setiap alasan reset

Dashboard menampilkan alasan ini di **Device → Restart dan pemulihan checkpoint**, dan `GET /api/crash`
mengembalikannya sebagai `resetReason`.

| Alasan | Penyebab umum | Yang perlu diperiksa |
| --- | --- | --- |
| `power_on` | Catu daya dinyalakan atau terputus | Normal setelah listrik padam. Entri berulang tanpa ada yang mematikan daya menandakan konektor longgar. |
| `software_restart` | Restart dari dashboard, perubahan pengaturan yang memerlukan restart, atau jalur pemulihan | Normal jika operator memintanya. |
| `panic` | Fault firmware: alokasi gagal, pointer tidak valid, assertion | Core dump biasanya tersimpan. Unduh lalu dekode backtrace-nya. |
| `task_watchdog`, `interrupt_watchdog`, `other_watchdog` | Task yang diawasi melewati tenggat atau interupsi berhenti berjalan | Periksa keluaran panic pada serial dan gunakan core dump untuk memeriksa stack task. |
| `brownout` | Tegangan catu turun, biasanya saat burst pengiriman Wi-Fi atau LoRa | Ukur catu 5 V saat berbeban dan perpendek atau pertebal kabel USB. Core dump tidak ditulis. |
| `external_pin` | Tombol RST atau adaptor serial USB me-reset board | Normal saat flashing atau saat serial monitor dibuka. |

Riwayat boot menyimpan delapan alasan terakhir, yang terbaru di depan, beserta penghitung total boot.
Riwayat disimpan di NVS dengan kunci `boot_hist` dan CRC tersendiri. Catatan yang rusak membuat riwayat
dimulai ulang dan tidak menghambat startup.

<a id="heap-evidence-from-the-previous-run"></a>

### Bukti kondisi heap dari sesi sebelumnya

Setiap detik, task dashboard menyimpan sampel ber-CRC di memori RTC yang dapat bertahan setelah restart.
Sampel mencakup waktu aktif dalam detik, heap bebas, nilai minimum heap bebas sejak boot, blok bebas
terbesar dalam byte, jumlah klien yang terhubung ke AP stasiun, dan ID jalur API terakhir yang diproses.
Jika data yang tersimpan masih valid setelah restart, tab Device menampilkan sampel terakhir dan stasiun
mencetak satu baris `[Boot] Previous run`. Sampel lengkap tersedia sebagai `previousRun` di `/api/crash`
dan sebagai `recovery.previousRun` di `/api/status`. Field `lastApiId` disertai `lastApiPath` dengan
nama jalur tetap tanpa parameter kueri. Reset saat daya dinyalakan mengabaikan sampel RTC. Field ini
juga dapat kosong jika restart terjadi saat startup atau ketika penulisan sampel terputus.

Stasiun juga mencetak `[Heap] free=... min=... largest=... main_free=... main_min=... main_largest=...
ap_clients=... uptime=...` setiap 60 detik. Nilai `main_` hanya mencakup RAM utama, sedangkan tiga nilai
pertama juga mencakup area terpisah yang lebih kecil. Nilai `min` menjumlahkan nilai terendah setiap area,
padahal setiap area dapat mencapai nilai terendahnya pada waktu berbeda, sehingga minimum sebenarnya sama
atau lebih tinggi. Nilai `main_min` hanya menggambarkan satu area sehingga tidak memiliki ketidakpastian itu. Buka **Arduino IDE Serial Monitor** pada **115200 baud** dan salin baris OUTPUT yang muncul ke obrolan
dukungan teknis bersama baris reset dan watchdog. Sampel terakhir menggambarkan kondisi heap sebelum
restart. Ukuran blok terbesar penting karena alokasi dapat gagal meskipun total heap bebas lebih besar
daripada ukuran blok yang diminta.

Setelah permintaan pertama dari suatu jenis, baris `[HeapUse]` muncul untuk `https` dan `page`. Isinya
jumlah permintaan, heap bebas dan blok terbesar sebelum dan sesudah permintaan terakhir, heap bebas
terendah selama permintaan itu (`min`), serta nilai terendah sejak boot (`least`), diikuti dua nilai yang
sama untuk RAM utama sebagai `main_min` dan `main_least`. `min=0` berarti
permintaan lain sedang diukur pada saat itu. Baris `[HeapUse] refused` menghitung pengiriman dan halaman
yang harus menunggu menurut penyebabnya: `_low` karena heap kurang dan `_busy` karena pengguna besar lain.
`rescue` menghitung percobaan pengiriman dengan cadangan yang lebih kecil. Pengiriman yang membuat heap
bebas turun di bawah 16 KB juga mencetak satu baris `[HeapTLS]`. Perintah diagnostik pertama mencetak
`[Heap] diagnostic log allocated`, dan heap bebas tetap sekitar 16 KB lebih rendah sampai restart
berikutnya. [Pembagian heap](REFERENCE.md#heap-admission) menjelaskan batasnya.

Saat startup, stasiun mencetak satu baris `[HeapBoot] <tahap> free=<byte> used=<byte>` per tahap di
**OUTPUT Arduino IDE Serial Monitor** yang sama pada **115200 baud**. Nilai `used` adalah heap yang dipakai
sejak baris sebelumnya, dan nilai negatif berarti heap dilepas. Urutan yang biasa adalah `setup entry`,
`display`, `queues`, `storage mounted`, `access point`, `web routes`, `uplink task`, `acquisition task`,
dan `settings loaded`, disusul `station connected` dan `first HTTPS session` saat masing-masing terjadi
untuk pertama kali. Task terakhir dimulai di kedua core sehingga urutan barisnya dapat bertukar, dan nilai
`used` kemudian mencakup pemakaian core lain di antaranya. Salin semua baris `[HeapBoot]` ke obrolan
dukungan teknis saat membandingkan dua versi firmware.

<a id="reading-the-crash-summary"></a>

### Membaca ringkasan crash

`crash.elfMatch` membandingkan prefiks ELF tersimpan dengan build aktif dan melaporkan `match`,
`different`, atau `unknown`. Prefiks yang berbeda menunjukkan dump dari build lain. Prefiks yang cocok
mengidentifikasi build dan dump itu masih bisa berasal dari boot sebelumnya. Alasan reset terakhir
dilaporkan terpisah.

Jika core dump yang valid tersedia, dashboard menampilkan panel **Catatan crash tersimpan** berisi nama
task, program counter tempat fault terjadi, alasan panic, dan backtrace sebagai satu baris alamat
heksadesimal. Field yang sama tersedia sebagai `recovery.crash` di `/api/status` dan sebagai `crash` di
`/api/crash`.

Untuk mendekode backtrace Anda memerlukan `firmware.elf` dari build yang persis mengalami crash. Panel
menampilkan 16 digit heksadesimal pertama SHA-256 ELF tersebut sehingga dapat dicocokkan dengan
`firmware/.pio/build/heltec_v3/firmware.elf` atau paket rilis. Pada terminal komputer di dalam
repositori, jalankan:

```text
~/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-addr2line -pfiaC -e firmware/.pio/build/heltec_v3/firmware.elf <alamat backtrace dari panel>
```

Hasilnya menampilkan fungsi dan baris sumber untuk setiap alamat. Baris pertama biasanya jalur abort
SDK, dan baris pertama dari `firmware/src` atau `firmware/lib` adalah tempat fault firmware dimulai.

Setelah reset karena task watchdog, dump biasanya mencatat task `IDLE` sebagai task yang sedang
berjalan. Di keluaran panic pada serial, cari task yang tercantum di bawah
**did not reset the watchdog** untuk mengetahui task yang melewati tenggatnya. Periksa stack task itu
pada dump lengkap untuk mencari lokasi task tertahan.

<a id="downloading-and-erasing-the-core-dump"></a>

### Mengunduh dan menghapus core dump

Core dump mentah berisi stack task dan isi RAM lain, yang dapat memuat potongan kredensial yang sedang
dipakai saat crash. Karena itu stasiun hanya mengirimkannya ke klien yang terhubung ke access point
milik stasiun, dan hanya dengan token sesi dashboard yang aktif.

1. Hubungkan ponsel atau laptop ke access point stasiun dan buka dashboard pada alamat AP.
2. Di **Device → Catatan crash tersimpan**, pilih **Unduh core dump**. Nama berkasnya `coredump-<awalan elf>.bin`.
3. Simpan berkas secara privat. Bagikan hanya kepada orang yang memelihara firmware.
4. Pilih **Hapus catatan crash** lalu konfirmasi. Dump tersimpan dan ringkasannya akan hilang. Sampel sesi sebelumnya tetap terlihat jika masih valid.

Route unduh dan hapus menjawab `403 ap_required` jika permintaan datang melalui antarmuka Wi-Fi klien
stasiun. Dalam mode dual, gunakan alamat AP meskipun perangkat sudah terhubung ke jaringan AP. Ringkasan
tetap dapat dibaca dari kedua antarmuka. Jika unduhan melaporkan memori hampir habis, tunggu beberapa
detik lalu coba lagi. Jika sesi dilaporkan kedaluwarsa setelah restart, muat ulang dashboard.

Untuk mendekode seluruh dump pada terminal komputer, pasang alat core dump ESP-IDF
(`pip install esp-coredump`) lalu jalankan:

```text
esp-coredump info_corefile --core-format raw --core coredump-<awalan elf>.bin firmware/.pio/build/heltec_v3/firmware.elf
```

Laporannya menampilkan setiap task, stack-nya, dan register pada saat fault.

<a id="crash-evidence-limitations"></a>

### Keterbatasan yang diketahui

Brownout atau listrik yang padam mendadak dapat menghentikan CPU sebelum SDK sempat menulis core dump.
Partisi core dump menampung satu catatan, dan crash berikutnya menggantikannya. Unduh catatan segera
setelah restart yang tidak terduga, lalu hapus agar panel hanya melaporkan fault baru. Panic handler SDK
menulis dump. Aplikasi menyimpan sampel heap satu detik secara terpisah, sehingga sampel bisa berasal
dari sebelum permintaan yang memicu crash. Jika heap terlalu kecil untuk mengurai permintaan atau
koneksi terputus di tengah transfer, dashboard melaporkan unduhan yang tidak selesai.

<a id="troubleshooting-table"></a>

### Pemecahan masalah berdasarkan gejala

| Gejala | Kemungkinan penyebab atau bukti | Tindakan |
| --- | --- | --- |
| Dashboard tidak terjangkau atau ponsel kelima gagal bergabung | IP atau kanal berubah, ponsel meninggalkan AP, atau empat klien sudah terhubung | Baca alamat pada OLED, periksa mode Wi-Fi, lalu bergabung kembali. Kosongkan satu slot AP jika perlu. [Pemulihan jaringan](#reach-the-application) |
| Dashboard terbuka tetapi meter offline | Format serial, ID slave, pengaturan arah, atau wiring A/B mungkin berbeda dari instalasi | Cocokkan dengan menu meter, simpan pengaturan yang diketahui, dan lakukan pembacaan terbatas. [Pemeriksaan konsol](#first-run-at-the-panel) |
| Exception ber-CRC sah atau kWh tidak sesuai | Probe berhasil berkomunikasi, tetapi alamat data, model, atau skala perlu dipastikan | Bandingkan word mentah dan nilai teknik dengan halaman tampilan yang sesuai. [Pemeriksaan profil listrik](#choosing-a-power-profile) |
| Checkpoint Missed atau batang per jam kosong | Jam tidak tersedia, pemeliharaan, pembacaan terlewat, gangguan penyimpanan, atau totalizer berubah tanpa kesinambungan | Periksa tanggal baris, umur sampel, jam, alarm, dan penyimpanan. [Batas waktu checkpoint listrik](#timing-and-admission) · [Catatan gas per jam](#hourly-records-and-alarms) |
| LittleFS gagal mount | Sistem berkas atau layout partisi perlu diperiksa | Ekspor data yang masih bisa diambil dan salin laporan penyimpanan. Ikuti prosedur mount ulang dan format dengan konfirmasi. [Pemulihan penyimpanan](#dashboard-storage-recovery) |
| Autentikasi Enterprise atau DHCP berhenti | Jam, trust, kredensial, atau lease bermasalah | Baca tahap autentikasi dan coba ulang dari AP pemulihan setelah memeriksa pengaturan terkait. [Pengaturan PEAP](#peap-connection-steps) |
| Radio mendengarkan tetapi belum pairing | Driver dapat aktif sebelum gateway menjawab | Periksa stack aktif, kanal, ID, kunci, dan ACK yang sesuai pada gateway. [Pemeriksaan LoRa raw](#check-the-installed-link) · [Status Adaptive](#read-adaptive-lora-status) |
| Website Connected tetapi nilai belum masuk | Heartbeat, lease live, dan ACK rekaman memiliki status sendiri | Periksa mode/profil, jam, dan umur sampel, lalu baca penghitung pengiriman. [Status HTTPS](#read-the-station-status) |
| Stasiun restart saat dibebani | Brownout, watchdog, dan panic meninggalkan bukti yang berbeda | Catat alasan boot, sampel heap terakhir, tegangan catu, atau core dump privat sesuai kasus. [Diagnosis crash](#crash-diagnosis) |

<a id="appendix"></a>

## A. Lampiran

<p align="center"><img src="../assets/modbus-fc03-frame.svg" alt="Byte permintaan dan balasan FC03 untuk alamat 0x0082, beserta CRC dan dekode ABCD." width="920"></p>
<p align="center"><sub><b>Gambar A.1</b> Contoh pertukaran Fort dengan data sintetis menunjukkan urutan byte, letak CRC, dan cara mendekode dua word menjadi pencacah tak bertanda.</sub></p>


<a id="integration-map"></a>

### Peta dashboard dan API lokal

| Fitur web | Jalur HTTP | Pemilik dan hasil |
| --- | --- | --- |
| Parameter node SX1262 dan kontrol pairing | `/api/lora/config`, `/api/lora/control` | Generasi setting core 1 terverifikasi, antrean radio core 0 terbatas |
| Protokol Adaptive-LoRa v7, unggah dan hapus credential | `/api/lora/stack`, `/api/lora/adaptive/credential`, `/api/lora/adaptive/credential/erase` | Input core 0 tervalidasi, penulisan NVS core 1 terverifikasi, protokol berlaku setelah reset |
| Waiver tunggu airtime Adaptive-LoRa | `/api/lora/adaptive/airtime/waive` | Pernyataan operator (`attestation=SILENT_ONE_WINDOW`); radio worker menerapkannya hanya sebelum frame pertama setelah boot |
| Pengukuran, kualitas, koneksi tersimpan dan Wi-Fi | `/api/status` | Snapshot akuisisi dan status jaringan core 0 |
| Koneksi meter dan scanner | `/api/config`, `/api/scan/start`, `/api/scan/cancel`, `/api/scan/apply` | Eksekusi core 1 melalui pembaca FC03 bersama |
| Setting uji, raw read, float dan resep diagnostik | `/api/diagnostic` GET/POST | FortDiagnostics core 1, FortTransport sama dengan produksi dan INO |
| Replay arah serta frame UART | `/api/uart` | Ring event software dengan informasi gap sequence |
| Capture dan ekspor transaksi mentah | `/api/trace`, `/api/trace/start`, `/api/trace/stop` | Salinan trace terbatas tanpa melewati validasi CRC |
| Core/task/heap | `/api/system` | Sampling tick dan metrik task milik aplikasi/idle |
| Mode jaringan, IP AP khusus dan kredensial | `/api/network` | Persistensi core 1 lalu pesan satu slot ke state machine Wi-Fi core 0 |
| Persetujuan sidik jari sertifikat PEAP pengganti | `/api/network/approve-peer` | AP yang dilindungi, sidik jari yang sama persis dan penulisan terverifikasi di core 1 sebelum mencoba lagi |
| Scan SSID terdekat | `/api/network/scan` GET/POST | Scan radio asinkron core 0 dan cache jaringan terlihat terbatas |
| Pengaturan animasi idle OLED dan bunyi saat menyala | `/api/display` | Preferensi layar ber-CRC di core 1 dan pemutaran di core 0 |
| Sinkronisasi RTC | `/api/time` | Aksi eksplisit operator |
| Mute alarm | `/api/mute` | Ubah mute alarm perangkat |
| Mode meter, pengaturan serial flow, skala gauge, dan ambang alarm | `/api/meter-source` | Bank terverifikasi dan perpindahan UART melalui antrean |
| API RGB lama | `/api/led` | Berstatus tidak tersedia pada Heltec V3.4 |
| Angka kumulatif terjadwal dan CSV checkpoint | `/api/checkpoints` | Salinan hari berjalan/pemulihan atau arsip CRC terbatas |
| Arsip dan CSV | `/api/history`, `/api/export` | Akses filesystem terbatas dengan aturan pemulihan |
| Muat ulang storage, format dari dashboard dan restart perangkat | `/api/storage/retry`, `/api/storage/format`, `/api/device/restart` | Format LittleFS mensyaratkan percobaan muat ulang yang gagal dan konfirmasi ketik `FORMAT`. Pemeliharaan menunggu sampai jendela perekaman listrik atau gas berakhir. |
| Laporan penyimpanan baca-saja | `GET /api/storage/inspect?token=…` | Gunakan token boot saat ini dari `/api/status` pada salah satu antarmuka lokal. Respons memuat alamat dan ukuran partisi, jumlah sektor 4 KiB kosong dan berisi, offset byte pertama yang berisi data relatif terhadap partisi (atau `null`), 32 byte awal dari dua blok dalam heksadesimal, serta petunjuk signature. HTTP 409 dikembalikan jika penyimpanan sedang terpasang, hilang, atau sibuk. |
| Ringkasan crash, unduh dan hapus core dump | `/api/crash`, `/api/crash/download`, `/api/crash/erase` | Ringkasan dan riwayat boot dapat dibaca dari kedua antarmuka. Unduh dan hapus memerlukan token sesi dan klien yang terhubung ke access point stasiun, karena dump berisi isi RAM. Lihat [diagnosis crash](#crash-diagnosis). |

HTTP 202 menandai perintah masuk antrean. Tunggu hasil dengan ID yang sama untuk memastikan penyimpanan.
Pemilik UART memeriksa kembali mode saat eksekusi. Hentikan dan Lanjutkan memakai jalur prioritas.
Polling berhenti saat panel detail ditutup. Browser berbagi satu slot API sampai seluruh respons
diterima, dengan batas aktif delapan detik.

<a id="discovery-and-named-device-api"></a>

### API discovery dan meter bernama

Adapter meter-lab menyediakan discovery serta registry flash yang sama dengan panel lokal melalui queue
pemilik. Request baca tidak mengganggu pengukuran. Alur operator serta batasnya dijelaskan pada
[Pencarian meter](#meter-discovery).

| Route | Methods | Perilaku |
| --- | --- | --- |
| `/api/meter-lab` | GET, POST | GET mengembalikan bukti serta record bernama, dengan `download=1` untuk ekspor JSON. POST mengantrekan `start`, `save`, `select` atau `remove` beserta ID penyelesaian. |
| `/api/meter-lab/stop` | POST | Stop prioritas untuk run yang cocok melalui token atomik terpisah tanpa membatalkan POST yang sudah diterima. |

[Diagnostik referensi Habuer](REFERENCE.md#habuer) memakai konsol dan transport yang sama. Pilih profil
sebelum membaca atau melakukan scan.

[Profil Acrel ACR/APM dan commissioning](REFERENCE.md#acrel-acr-and-apm) menjelaskan ID tambahan, energi
Float32, perbedaan manual serta alur verifikasi perangkat tersimpan.

ADL400 tetap satu pilihan model dengan preset pembandingan diagnostik tanpa pemilih sumber.
[ADL400](REFERENCE.md#acrel-adl400).

<a id="glossary"></a>

### Glosarium

| Istilah | Arti pada stasiun |
| --- | --- |
| ACK, tanda terima | Konfirmasi penerimaan. ACK radio dan tanda terima website menunjukkan tahap pengiriman yang berbeda. |
| AP, STA, SSID | Titik akses stasiun, koneksi klien stasiun ke router, dan nama jaringan Wi-Fi. |
| Checkpoint, rentang baca, kontinuitas | Pengamatan kWh kumulatif yang disimpan, waktu aktual request dan responsnya, serta generasi akuisisi kontinu yang menentukan apakah selisih boleh dihitung. |
| CRC, pemeriksaan integritas | Checksum untuk menolak frame Modbus atau rekaman flash yang rusak. |
| CT dan PT, rasio trafo | Rasio trafo arus dan tegangan. Profil meter menentukan apakah counter sekunder perlu dikalikan dengan rasio ini. |
| FC03 dan alamat PDU | Fungsi Modbus Read Holding Registers dan alamat berbasis nol yang dikirim melalui bus. |
| NVS dan LittleFS | Penyimpanan pengaturan dalam flash dan sistem berkas arsip lokal perangkat. |
| PEAP, RADIUS, dan sertifikat leaf | Terowongan autentikasi Enterprise, infrastruktur server autentikasi, dan sertifikat entitas akhir milik server. |
| LoRa raw, SX1262, dan CAD | Opsi radio langsung, transceiver bawaan, dan pemeriksaan aktivitas kanal sebelum transmisi. |
| Cursor rekaman | Posisi rekaman yang sudah dikonfirmasi melalui satu jalur pengiriman. |
| RTC, UTC, WIB, dan SNTP | Jam perangkat keras, acuan waktu UTC, Waktu Indonesia Barat (UTC+7), dan sinkronisasi waktu jaringan sebagai cadangan. |
| Totalizer dan Nm³ | Penghitung volume kumulatif gas dan satuan volume yang dikoreksi ke kondisi standar. Nm³/h adalah satuan laju alirnya. |

<a id="list-of-figures"></a>

### Daftar gambar

| Gambar | Keterangan |
| --- | --- |
| [Gambar 0.1](#using-the-manual) | Lencana ini menunjukkan versi firmware saat ini. |
| [Gambar 1.1](#system-overview) | Satu master Modbus RTU membaca meter yang dipilih dan melayani akses lokal serta pengiriman yang telah dikonfigurasi. |
| [Gambar 1.2](#system-overview) | Tugas UI dan akuisisi bertukar perintah dan snapshot melalui antrean RTOS. |
| [Gambar 2.1](#hardware-and-wiring) | Pengkabelan dengan kendali arah manual menghubungkan terminal Fort 58/A dan 59/B, RTC eksternal, serta buzzer pasif ke stasiun. |
| [Gambar 2.2](#rev-5-wiring) | Modul arah otomatis yang didukung memakai sambungan silang TXD dan RXD serta membiarkan GPIO arah eksternal tidak tersambung. |
| [Gambar 3.1](#building-and-flashing) | Toolchain dengan versi terkunci memakai ulang cache SDK yang cocok dan menghasilkan image untuk offset flash yang tercantum. |
| [Gambar 4.1](#first-commissioning) | Saat menyala, stasiun menahan gambar awal OLED, memeriksa penyimpanan, mengaktifkan AP, dan memulai akuisisi. |
| [Gambar 4.2](#first-commissioning) | Render representatif ini menampilkan ulang bitmap pembuka logis berukuran 128 × 64 sebelum layar pemuatan. |
| [Gambar 5.1](#daily-operation) | Sepuluh checkpoint WIB menerima pembacaan yang lolos validasi dalam lima detik sejak waktu target. |
| [Gambar 5.2](#oled-and-user-button) | Layar mode daya yang representatif menampilkan pemuatan, data langsung, checkpoint, koneksi, dan diagnostik. |
| [Gambar 5.3](#oled-and-user-button) | Tiga frame representatif menampilkan animasi saat idle yang didekode dari data animasi firmware. |
| [Gambar 5.4](#clock) | DS3231 yang valid diprioritaskan sebelum waktu sementara dari SNTP yang masih segar, dengan perbaikan yang melindungi hari yang sudah tercatat. |
| [Gambar 6.1](#gas-flow-operation) | Pembacaan yang diterima tepat waktu pada awal jam masuk ke arsip LittleFS khusus yang diperiksa dengan CRC dan disimpan selama 62 hari. |
| [Gambar 7.1](#networking) | Dasbor yang sama dapat diakses melalui antarmuka AP dan klien yang aktif sesuai mode tersimpan. |
| [Gambar 7.2](#network-selection-custom-ip-and-oled) | Tampilan OLED representatif menunjukkan alamat AP dan stasiun bersama status LoRa wire v1. |
| [Gambar 7.3](#scan-progress-and-recovery) | Stasiun siap setelah menerima GOT_IP baru seusai persiapan, autentikasi, dan perolehan alamat. |
| [Gambar 7.4](#enterprise-connection-and-storage) | Stasiun memakai PEAP dan memeriksa kepercayaan server yang dikonfigurasi sebelum autentikasi tahap dalam. |
| [Gambar 7.5](#station-to-website) | Satu worker HTTPS menangani heartbeat, data gas langsung dengan izin sementara, dan pengiriman arsip dengan kursor persisten terpisah. |
| [Gambar 8.1](#lora) | Pengkabelan logis radio internal menunjukkan SPI, jalur kontrol, sakelar RF, dan TCXO. |
| [Gambar 8.2](#adaptive-lora) | Bitmap bertanda tangan dari gateway mengonfirmasi penerimaan sebelum stasiun menyimpan kursor pengiriman persisten. |
| [Gambar 9.1](#data-integrity) | Core 1 menulis checkpoint ber-CRC melalui NVS dan LittleFS yang diverifikasi serta mempertahankan data pemulihan saat perangkat dimulai ulang. |
| [Gambar 9.2](#storage-after-a-power-cut) | Pemulihan setelah perangkat menyala ulang mempertahankan checkpoint valid dan memulai interval kontinuitas baru. |
| [Gambar 10.1](#diagnostics-and-troubleshooting) | Kegagalan pertama yang terlihat menentukan pemeriksaan meter, skala, jaringan, situs web, LoRa, atau proses build. |
| [Gambar 10.2](#diagnostic-console) | Permintaan diagnostik baca-saja memakai pemilik UART yang sama, dan percobaan diagnostik aktif tidak masuk ke catatan produksi. |
| [Gambar 10.3](#meter-discovery) | Survei baca-saja dengan batas yang jelas memberi bukti komunikasi untuk pemilihan profil secara eksplisit setelahnya. |
| [Gambar 10.4](#sketch-wiring-and-timing) | Permintaan FC03 delapan byte dikirim saat driver aktif, kemudian stasiun menunggu balasan hingga batas waktu. |
| [Gambar A.1](#appendix) | Contoh pertukaran Fort dengan data sintetis menunjukkan urutan byte, letak CRC, dan cara mendekode dua word menjadi pencacah tak bertanda. |
