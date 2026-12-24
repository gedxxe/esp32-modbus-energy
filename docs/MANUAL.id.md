# Manual Midea Energy Station

[English](MANUAL.md) · **Bahasa Indonesia**

Manual ini untuk orang yang memasang, menyalakan, memakai, dan memperbaiki station. Isinya sesuai firmware 4.2.0-rc.17. Peta register dan format ada di [referensi teknis](REFERENCE.md) (bahasa Inggris). Setiap perintah menyebut tempatnya:

| Tempat | Arti |
| --- | --- |
| **Terminal komputer** | Shell di komputer Anda, di folder yang disebut langkahnya |
| **Dashboard** | Halaman station, misalnya `http://192.168.4.1` |
| **Input perintah** | Kolom di dashboard pada **Koneksi meter → Konsol diagnostik**. Pilih **Jalankan perintah** setelah setiap baris |
| **INPUT Serial Monitor** | Baris input Serial Monitor Arduino IDE pada 115200 baud dengan **Newline**. Tekan Enter setelah setiap baris |

Jawaban station adalah **OUTPUT**. Salin ke chat support jika Anda perlu bantuan.

## 1. Fungsi station

Station adalah board Heltec WiFi LoRa 32 V3.4 dengan modul RS485, modul jam, dan buzzer. Station membaca satu meter listrik atau satu flow meter gas, menyimpan pembacaan terjadwal di flash, dan menampilkannya di halaman lokal. Data dapat dikirim ke website lewat Wi-Fi atau Gateway LoRa. [Gambar 2](#fig-architecture) menunjukkan bagian-bagiannya.

<a id="fig-architecture"></a>

![Gambar 2. Task, antrean, dan hardware station](assets/architecture.svg)

- Station adalah satu-satunya master Modbus di bus RS485. Station hanya membaca (fungsi 03) dan tidak pernah menulis ke meter.
- Perekaman berjalan tanpa browser, router, atau website. Yang diperlukan: listrik, jam yang valid, meter yang menjawab, dan penyimpanan yang berfungsi.
- Jadwal dan tanggal rekaman memakai WIB (UTC+7). Modul jam menyimpan UTC.

## 2. Hardware dan pengkabelan

<a id="rev-5-wiring"></a>

### 2.1 Pengkabelan station, Rev.5

[Gambar 3](#fig-wiring-overview) menunjukkan pengkabelan logis, bukan foto board.

<a id="fig-wiring-overview"></a>

![Gambar 3. Pengkabelan station, Rev.5](assets/wiring-overview.svg)

**Catu daya.** Pakai USB atau catu daya 5 V DC terisolasi. Jangan pernah membawa 220 VAC ke perfboard. Biarkan area HLK yang belum dirutekan tanpa listrik.

Pad dilihat dari sisi komponen dengan USB di kanan, baris A sampai AA, kolom 1 sampai 22. Nomor JP3 berasal dari skema Heltec V3.2. Cocokkan dengan board V3.4 Anda sebelum menyolder.

| Sinyal Heltec | Ke | Pad Rev.5 |
| --- | --- | --- |
| GPIO42, UART TX (JP3.7) | DI RS485 | J16 → K1 |
| GPIO40, UART RX (JP3.9) | RO RS485 | J14 ← K4 |
| GPIO41, arah (JP3.8) | DE dan /RE RS485, disatukan | J15 → K2/K3 |
| GPIO6, SDA (JP3.17) | SDA DS3231 | J6 ↔ P13 |
| GPIO7, SCL (JP3.18) | SCL DS3231 | J5 → Q13 |
| GPIO5, PWM (JP3.16) | I/O modul buzzer | J7 → W13 |
| 3V3 | VCC RS485, DS3231, dan buzzer | J21 → AA4, O13, X13 |
| GND | GND RS485, DS3231, dan buzzer | J22 → AA1, N13, V13 |
| 5V dan GND | Input 5 V DC terisolasi, opsional | A21 dan A22 |

- Pasang pull-down 10 kΩ dari GPIO41 ke GND, agar modul RS485 tetap menerima selama reset.
- Jangan pakai GPIO47 dan GPIO48. Keduanya gagal dalam tes di board station. Lepas kabel ini dari board lama.
- Modul RS485 harus bekerja dengan sinyal 3,3 V.
- Buzzer adalah modul pasif tiga pin yang berbunyi saat inputnya LOW. Jika berbunyi saat reset, pasang pull-up 10 kΩ dari input ke 3V3.
- Alamat DS3231 adalah 0x68. Modulnya harus punya resistor pull-up di SDA dan SCL. Biarkan SQW dan 32K terbuka.
- OLED, tombol USER (GPIO0), LED status (GPIO35), dan radio ada di board Heltec. Di radio, DIO2 mengatur saklar RF dan DIO3 memberi daya TCXO 1,8 V.

**Modul RS485 dengan arah otomatis.** Hubungkan RXD (input TTL) ke GPIO42 dan TXD (output TTL) ke GPIO40. Biarkan GPIO41 terbuka dan pilih **Modul otomatis: tanpa GPIO arah** di dashboard. Jangan pernah memakai pengaturan ini dengan pin DE dan /RE.

**Netlist:** [Fort](wiring-netlist.csv), [Acrel ADL400](wiring-acrel-adl400.csv), [Habuer](wiring-habuer.csv), [radio onboard](wiring-lora.csv).

### 2.2 Terminal meter

[Gambar 4](#fig-wiring-meters) menunjukkan terminal komunikasi. Hubungkan A ke A dan B ke B.

<a id="fig-wiring-meters"></a>

![Gambar 4. Terminal komunikasi setiap meter](assets/wiring-meters.svg)

| Meter | A | B | Baud rate tertinggi |
| --- | --- | --- | --- |
| Fort | 58 | 59 | 38400 |
| Acrel ADL400 | 21 (A1) | 22 (B1) | 19200 |
| Acrel APM800/801/810 | 21 (A1) | 22 (B1) | 38400 |
| Acrel ACR10R-DxxTE | label A | label B | 38400 |
| Habuer | label A | label B | 38400 |
| Schneider PM5100 series | label + dan − | label + dan − | 38400 |
| Flow meter turbin gas | label A | label B | 9600 |

- **Terminal 70/COM Fort milik input saklar. Jangan pernah memakainya sebagai ground RS485.**
- **ACR10R:** kabelnya punya kawat ketiga, COM2. Jangan pernah menghubungkan COM2 ke tanah.
- **Schneider:** dokumen proyek ini tidak menyebut mana dari + dan − yang merupakan A. Periksa manual meter dan modul.
- Pakai kabel twisted pair berpelindung, jauh dari kabel daya. Fort meminta minimal 0,5 mm². Acrel menghubungkan pelindung ke tanah dan menyarankan resistor 120 Ω sampai 10 kΩ antara A dan B di meter terakhir.
- Panel berisi tegangan berbahaya. Hanya orang yang berkualifikasi boleh bekerja di terminal meter.

<a id="check-before-power"></a>

### 2.3 Periksa sebelum menyalakan

1. Cocokkan setiap kabel dengan tabel pad.
2. Ukur bahwa 3V3, 5V, dan GND tidak saling hubung singkat.
3. Pastikan DE dan /RE terhubung ke GPIO41 dan pull-down 10 kΩ terpasang.
4. Periksa A dan B di kedua ujung, dan pastikan terminal 70 Fort kosong dari kabel ini.
5. Pasang antena untuk frekuensi kerja di konektor U.FL LoRa.
6. Pastikan tidak ada tegangan listrik PLN di perfboard. Lalu hubungkan USB atau 5 V DC.

<a id="building-and-flashing"></a>

## 3. Build dan flash

### 3.1 Image yang cocok

Satu-satunya target adalah Heltec WiFi LoRa 32 V3.4: ESP32-S3FN8, flash 8 MB, tanpa PSRAM.

| Image | Untuk |
| --- | --- |
| Image rilis publik | Station untuk pemakaian lokal atau hanya LoRa. Tanpa key website, jadi upload HTTPS berhenti |
| Image privat | Hanya station yang `iot_credentials.local.h`-nya ikut di-build |

**Jangan pernah membagikan image privat atau header-nya.** Keduanya berisi device ID dan key website sebagai teks biasa. Beri label station pada setiap file, karena log serial tidak menampilkan device ID website. Jangan simpan keduanya di Git, chat, atau rilis.

### 3.2 Build dan upload dengan PlatformIO

Di **terminal komputer**, di folder utama repository:

```text
python tools/setup-core.py
pio run -d firmware -e heltec_v3
pio run -d firmware -e heltec_v3 -t upload
pio device monitor -d firmware -e heltec_v3
```

- Untuk station dengan upload website, letakkan dulu header-nya di `firmware/include/` ([bagian 8.2](#register-a-station)).
- `setup-core.py` memasang alat build dengan versi tetap. Jika menemukan PlatformIO Core lain, atur `PLATFORMIO_CORE_DIR` ke folder terpisah tanpa spasi dan jalankan lagi. Jika `pio` tidak ditemukan, jalankan `-m platformio` dengan Python yang ditampilkan skrip.
- Build pertama dapat memakan waktu sekitar 30 menit.
- Tutup semua serial monitor sebelum upload.
- Di VS Code, buka folder `firmware` dan pilih **heltec_v3 → General → Upload**.
- Untuk masuk bootloader secara manual, tahan USER, tekan RST, lepas USER.
- `Error removing framework libs`: tutup VS Code dan serial monitor, tunggu antivirus, lalu build lagi di terminal baru.

Setelah perubahan di `web/`, jalankan `npm ci`, `npm run build:web`, dan `npm run check:web` dengan Node 24.22.1. `python tools/package.py` membuat rilis publik dari build bersih tanpa header privat.

<a id="release-images"></a>

### 3.3 Flash image rilis

| File | Alamat | Kegunaan |
| --- | --- | --- |
| `energy-station-factory.bin` | 0x0 | Hanya board kosong. Menghapus pengaturan dan checkpoint tersimpan |
| `energy-station-app.bin` | 0x10000 | Aplikasi, untuk board dengan susunan partisi ini |
| `bootloader.bin`, `partitions.bin`, `boot_app0.bin` | 0x0, 0x8000, 0xE000 | Komponen untuk board kosong |

**Board kosong.** Buka **terminal komputer PowerShell** di folder berisi file `.bin`. Ganti `COM5`. Versinya harus esptool 5.

```powershell
$pioPython = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\python.exe'
& $pioPython -m esptool version
& $pioPython -m esptool --chip esp32s3 --port COM5 --baud 460800 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 energy-station-app.bin
```

Susunan partisi baru tidak memindahkan file lama. Ekspor dulu sebelum flash.

**Pada station yang berisi rekaman, jangan pernah memakai** `erase-flash`, `write-flash --erase-all`, `pio run -t erase`, `pio run -t uploadfs`, image factory, perintah empat file di atas, atau **Erase All Flash Before Sketch Upload** di Arduino IDE.

<a id="update-an-installed-station"></a>

### 3.4 Update station terpasang tanpa kehilangan data

Bawa esptool 5, driver CP2102, image baru dan lama, URL website, dan file root CA. Berhenti di langkah pertama yang gagal.

Mulai segera setelah jam penuh (gas) atau checkpoint (listrik). Pembacaan yang terlewat tidak dapat diambil lagi.

1. **Versi.** Di Serial Monitor pada 115200 baud, tekan RST dan baca `[Boot] Energy Station …` di OUTPUT.
2. **Kabel.** Cocokkan kabel RS485 dengan [bagian 2.1](#rev-5-wiring). Versi sebelum 4.2.0-rc.9 memakai GPIO48, GPIO47, dan GPIO4. Ubah kabel board seperti itu dalam kunjungan yang sama, atau jangan update.
3. **Posisi dan CSV.** Buka `/api/status` di browser. Catat `iot.lastAckDay`, `iot.lastAckSlot`, dan `iot.trendQueued`. Unduh file CSV ([bagian 5.3](#collect-readings)). Tutup halaman.
4. **Salinan flash lama.** Tutup Serial Monitor dan jalankan perintah `read-flash` di bawah. Selama itu station tidak merekam. File ini berisi key dan password Wi-Fi: jaga kerahasiaannya.
5. **Aplikasi baru.** Periksa labelnya: pakai hanya image privat station ini. Image publik menghentikan upload website, dan image station lain mengirim dengan identitas station itu. Lalu jalankan perintah `write-flash`. Hanya aplikasi yang ditulis.
6. **Jangan tekan USER saat start.** Jika OLED menampilkan `Storage not ready` dan `Hold USER for 5 sec`, jangan tahan tombol dan jangan format: keduanya menghapus rekaman. Tulis kembali image lama dan buka [bagian 10.3](#storage-recovery).
7. **Log.** OUTPUT harus menampilkan `[Storage] LittleFS mount=OK`. Dengan website privat, harus ada juga `[IoT] website endpoint set over USB, trust=private CA`. Jika tidak, masukkan endpoint lagi ([bagian 8.4](#private-website-endpoint)).
8. **Pembacaan, waktu, jaringan.** Bandingkan nilai live dengan meter, lalu periksa waktu dan alamat di OLED. Jika jaringan perusahaan meminta persetujuan sertifikat baru, lihat [bagian 7.2](#enterprise-wi-fi).
9. **Website.** Kartu yang benar harus menjadi Connected. Periksa tabel di bawah selama 15 menit.
10. **Satu rekaman.** Tunggu sampai rekaman berikutnya ada di website. Station gas menampilkan `[Gas history] saved UTC hour`.

Langkah 4:

```powershell
$pioPython = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\python.exe'
& $pioPython -m esptool --chip esp32s3 --port COM5 --baud 460800 read-flash 0 0x800000 old-full.bin
```

Langkah 5, di jendela yang sama dan hanya jika salinannya lengkap (8.388.608 byte):

```powershell
& $pioPython -m esptool --chip esp32s3 --port COM5 --baud 460800 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x10000 station-app.bin
```

| Baris di OUTPUT | Baik jika |
| --- | --- |
| `[Upload] … ack day= slot=` | Sama seperti sebelum update, atau lebih baru |
| `[Upload] … queued= waiting=` | Keduanya turun |
| `[HTTPS] … hb_ok= memory_failures=` | `hb_ok` naik, `memory_failures` 0 |
| `[Heap] free= largest=`, halaman ditutup, setelah 5 menit | Dengan CA privat: minimal 67.328 dan 17.396. Jika `free` tetap di bawah 50.944, upload biasa tidak dapat mulai: jangan tinggalkan station |

**Kembali ke versi lama.** Tulis aplikasi lama ke `0x10000`. Jika file tidak ada, baca dari board sebelum langkah 5: pakai perintah langkah 4, tetapi akhiri dengan `read-flash 0x10000 0x300000 old-app.bin`. File ini juga berisi key. Versi sebelum 4.2.0-rc.9 juga perlu kabel lama.

<a id="first-commissioning"></a>

## 4. Commissioning pertama

[Gambar 5](#fig-boot-flow) menunjukkan proses start. OLED menampilkan logo selama tiga detik. Station juga start tanpa OLED.

<a id="fig-boot-flow"></a>

![Gambar 5. Proses start station](assets/boot-flow.svg)

<a id="open-the-page"></a>

### 4.1 Buka halaman

1. Nyalakan station. Jangan tekan USER.
2. Di ponsel atau komputer, sambungkan ke Wi-Fi **Midea Engineering-XXXXXXXXXXXX**. 12 karakter itu adalah Device ID board. Password: **betahdijre12345**. Password ini publik, sama di semua station dan tidak dapat diubah. Selama access point aktif, siapa pun di dekat station dapat tersambung, membaca nilai dan mengubah pengaturan. Mode **Client dengan pemulihan AP** menutupnya selama station tersambung ([bagian 7.1](#connect-to-wi-fi)).
3. Tetap tersambung jika ponsel melaporkan tidak ada internet.
4. Buka `http://192.168.4.1` di browser.
5. Pilih **English** atau **Indonesia** di daftar bahasa di atas. Versi firmware ada di bawah.

### 4.2 Atur jam

Periksa tanggal dan waktu komputer atau ponsel Anda. Di dashboard, buka **Perangkat & arsip → Waktu** dan pilih **Sinkronkan RTC dari browser**. Cocokkan waktu WIB yang tampil.

Langkah ini perlu DS3231 yang berfungsi. Tanpa itu halaman menjawab `rtc_write_failed`, dan station mengambil waktu dari jaringan: hubungkan Wi-Fi dulu ([bagian 7.1](#connect-to-wi-fi)), lalu lanjutkan di sini.

<a id="choose-the-meter"></a>

### 4.3 Pilih meter

Station baru perlu satu kali simpan, walaupun nilai yang tampil sudah benar. Untuk meter gas, buka [bagian 6](#gas-flow-meter).

1. Baca slave ID, baud rate, dan parity di menu meter.
2. Di dashboard, buka **Koneksi meter → Mode meter**, pilih **Meter listrik** dan **Simpan mode meter**.
3. Di **Koneksi serial**, pilih **Model meter** dan isi **Slave ID**, **Baud rate**, dan **Parity / stop bit**.
4. Untuk Rev.5, pilih **Manual: GPIO41 mengendalikan DE dan /RE**.
5. Pilih **Simpan koneksi** dan tunggu konfirmasi.

Acrel ACR10R dan APM juga perlu perangkat tersimpan dengan profil terkonfirmasi sebelum merekam ([bagian 11.4](#meter-discovery)).

**Slave ID tidak diketahui.** Simpan model meter, lalu pakai **Cari meter**: isi ID pertama dan terakhir, biarkan **Baud/parity tersimpan saat ini**, pilih **Scan meter**, lalu **Terapkan hasil**. Hasil berarti meter menjawab dua kali. Jawaban error (exception) juga dihitung, jadi hasil tidak membuktikan modelnya. 16 ID yang diam perlu sekitar 35 detik, semua format dan ID sekitar tiga jam. Perekaman dijeda selama scan.

<a id="compare-the-reading"></a>

### 4.4 Bandingkan pembacaan dengan meter

Meter yang menjawab masih bisa memakai profil yang salah. Bandingkan dulu.

| Meter | Bandingkan dengan |
| --- | --- |
| Fort | kWh aktif impor primer, serta PT dan CT. Station menerapkan PT dan CT satu kali |
| Acrel ADL400 | Total kWh aktif, bukan forward saja. PT dan CT diterapkan satu kali |
| Habuer | Total kWh. Tanpa rasio |
| Acrel ACR10R, APM | kWh aktif impor, sisi primer. Tanpa rasio. Profil ini masih kandidat sampai perbandingan ini selesai |
| Schneider PM5100 series | kWh aktif **Delivered + Received** (register 2704), bukan Delivered saja (2700). Diuji pada PM5110 |
| Turbin gas | Flow standar dalam Nm³/h dan total standar dalam Nm³ |

Alamat dan skala: [Meter profiles](REFERENCE.md#meter-profiles).

### 4.5 Serah terima

1. Bandingkan nilai live dengan layar meter, dan foto layarnya.
2. Tes halaman OLED, **Senyapkan alarm**, dan buzzer.
3. Putuskan ponsel dan tunggu rekaman terjadwal. Bandingkan nilai, waktu, dan CSV-nya dengan meter.
4. Ekspor data, matikan lalu nyalakan station. Rekaman harus tetap sama dan jam benar.
5. Tes mode jaringan akhir, dan access point saat router mati.
6. Pastikan tidak ada reset saat Wi-Fi dan radio aktif.
7. Catat versi firmware, pengaturan, dan hasilnya.

<a id="move-a-station"></a>

### 4.6 Pindahkan station

Rekaman tetap ada di flash. Jam atau checkpoint selama tanpa listrik hilang.

**Meter yang sama di tempat lain, atau jaringan lain:**

1. Dengan website, tunggu sampai `iot.lastAckDay` dan `iot.lastAckSlot` di `/api/status` menunjukkan rekaman terbaru. Unduh file CSV ([bagian 5.3](#collect-readings)).
2. Matikan listrik segera setelah jam penuh (gas) atau checkpoint (listrik).
3. Di tempat baru, lakukan pemeriksaan di [bagian 2.3](#check-before-power). Nyalakan listrik dan jangan tekan USER.
4. Periksa waktu. Tanpa DS3231 station baru merekam lagi setelah jaringan memberi waktu.
5. Jika jaringan lama tidak terjangkau, access point terbuka sendiri. Sambungkan dan simpan jaringan baru ([bagian 7.1](#connect-to-wi-fi)). Sertifikat RADIUS yang lain perlu persetujuan baru ([bagian 7.2](#approve-certificate)).
6. Bandingkan pembacaan dengan meter dan tunggu satu rekaman.

**Meter lain.** Jangan pernah melanjutkannya di kartu meter lama: nilai counter-nya berbeda. Setelah langkah 1, daftarkan kartu baru dan buat image baru ([bagian 8.2](#register-a-station)). Flash image itu, lalu simpan lagi mode dan koneksi meter ([bagian 4.3](#choose-the-meter)).

<a id="replace-a-unit"></a>

### 4.7 Ganti unit

Board baru melanjutkan di kartu website yang sama. Rekaman lama tidak ikut pindah: tetap ada di board lama dan di website.

1. Jika unit lama masih berfungsi, tunggu sampai rekaman terakhirnya terkirim dan unduh file CSV. Catat pengaturan meter, jaringan, alamat website, server waktu, dan pengaturan LoRa. Lalu matikan dan lepaskan unit itu.
2. Di website, pilih **Replace key** di kartu dan unduh header baru. Sejak itu board lama tidak dapat mengirim, termasuk rekaman yang masih menunggu.
3. Build image privat baru dan flash board baru ([bagian 3](#building-and-flashing)).
4. Hubungkan board ([bagian 2.1](#rev-5-wiring)) dan lakukan commissioning pertama mulai [bagian 4.1](#open-the-page).
5. Isi lagi yang tidak ada di image: alamat website dan CA ([bagian 8.4](#private-website-endpoint)), server waktu ([bagian 5.4](#clock)), login Wi-Fi, dan pengaturan LoRa dengan kredensialnya ([bagian 9.1](#wire-v1) atau [9.2](#adaptive-lora)).
6. Kartu harus menjadi Connected. Tunggu satu rekaman dan bandingkan dengan meter.

Jangan pernah menjalankan kedua board dengan `device_id` yang sama. Jika keduanya merekam jam yang sama, website menyimpan rekaman pertama dan menolak yang kedua ([bagian 8.3](#refused-records)). Board lama masih menyimpan rekaman, password, dan key tanpa enkripsi: simpan di tempat terkunci.

## 5. Pemakaian harian

### 5.1 Halaman

**Ringkasan** menampilkan pembacaan dan rekaman. **Koneksi meter** berisi koneksi meter dan diagnostik. **Perangkat & arsip** berisi penyimpanan, jaringan, LoRa, OLED, dan jam.

- Lihat umur sampel. Tanda strip berarti tidak ada pembacaan valid, bukan nol.
- **Komunikasi langsung** memutar ulang request asli dengan lambat. Warna kuning menandai jawaban yang tidak lolos pemeriksaan atau melaporkan error.
- Perintah yang "masuk antrean" belum berarti berhasil. Paling banyak empat perintah menunggu, setelah itu jawabannya `queue_busy`. Tunggu konfirmasi. Jika sesi berakhir, muat ulang halaman.

### 5.2 OLED, tombol USER, dan LED

[Gambar 6](#fig-oled-screens) menunjukkan halamannya. Satu ketukan USER membuka halaman berikutnya.

<a id="fig-oled-screens"></a>

![Gambar 6. Halaman OLED](assets/oled-screens.svg)

| Halaman | Isi |
| --- | --- |
| 1 | `MIDEA \| ENERGY`: kWh, waktu, alamat. Mode gas: `GAS TURBINE FLOW` |
| 2 | `MORNING CAPTURES`. Mode gas: `HOURLY CONSUMPTION`, 24 batang |
| 3 | `EVENING CAPTURES`. Tidak ada di mode gas |
| 4 | `WI-FI / LORA`: alamat station (STA), alamat access point (AP), status radio wire v1 |
| 5 | `DIAGNOSTICS`: error, sumber jam, penyimpanan, pengaturan serial, senyap |

- Tahan USER sekitar satu detik: di halaman capture muncul pembacaan berikutnya dari lima, di halaman lain alarm disenyapkan atau diaktifkan.
- `APPROVE LOGIN SERVER?` menggantikan semua halaman paling lama 60 detik jika seseorang meminta persetujuan sertifikat ([bagian 7.2](#approve-certificate)). `DOWNLOAD CORE DUMP?` melakukan hal yang sama untuk unduhan ([bagian 11.5](#crash-diagnosis)). Hanya saat itu ketukan menyetujui dan menahan tombol menolak.
- Tekanan pertama saat screensaver hanya membangunkan layar. Atur waktunya di **Screensaver OLED**: 10 sampai 3600 detik, bawaan 60, 0 berarti mati.
- LED menyala selama access point atau koneksi client tersedia.

**Buzzer.** Melodi pendek berbunyi saat start. **Bunyi saat perangkat menyala** di panel OLED mematikannya. Alarm adalah dua nada sekitar setiap sepuluh detik. **Senyapkan alarm** di **Perangkat & arsip** menghentikan bunyinya. Alarm tetap terlihat.

<a id="collect-readings"></a>

### 5.3 Checkpoint meter listrik

[Gambar 7](#fig-checkpoint-schedule) menunjukkan sepuluh checkpoint: 06.00, 06.30, 07.00, 07.30, 08.00, 17.00, 17.30, 18.00, 18.30, dan 19.00 WIB.

<a id="fig-checkpoint-schedule"></a>

![Gambar 7. Sepuluh checkpoint dalam sehari](assets/checkpoint-schedule.svg)

1. Buka **Ringkasan → Checkpoint kWh terjadwal**.
2. Periksa tanggal rekaman dan pilih **Pagi** atau **Sore**.
3. Pilih **Unduh CSV checkpoint**. Untuk hari sebelumnya, buka dulu **Rekaman checkpoint sebelumnya**.

| Status | Arti |
| --- | --- |
| **Tercatat** | Pembacaan valid pertama dalam lima detik setelah waktu jadwal. Tidak pernah berubah |
| **Menunggu** | Baris belum final |
| **Terlewat** | Tidak ada pembacaan valid dalam lima detik itu. Station tidak pernah mengisinya belakangan |

- Satu baris adalah kWh kumulatif dengan waktu baca sebenarnya. Kolom CSV kosong bukan nol.
- **Tampilkan selisih antar-checkpoint** perlu dua baris tercatat dengan meter dan pengaturan yang sama, tanpa restart di antaranya. Tidak ada selisih dari 08.00 ke 17.00.
- Counter yang turun tetap disimpan tetapi memutus selisih. Kenaikan di atas 100 MW ditolak. Jika pembacaan yang ditolak saling cocok selama 10 detik, misalnya setelah meter diganti, stasiun melanjutkan dari counter baru tanpa selisih. Pembacaan yang kembali ke counter lama dalam 15 detik setelah turun langsung diterima.
- Station menyimpan hari ini dan 30 hari sebelumnya.
- Baris terlewat jika tidak ada listrik, jam, atau jawaban meter, dan selama scan, survei, atau tes diagnostik.
- **Arsip CSV** dan **Jadwal interval sebelumnya dan analisis** berisi estimasi setengah jam. Untuk pembacaan meter, pakai checkpoint.

<a id="clock"></a>

### 5.4 Jam

[Gambar 8](#fig-clock-source) menunjukkan pilihannya. DS3231 yang valid didahulukan. Tanpa itu, station memakai waktu jaringan yang umurnya kurang dari 72 jam. Tanpa keduanya station tidak merekam, tetapi pembacaan live tetap berjalan.

<a id="fig-clock-source"></a>

![Gambar 8. Pilihan sumber jam](assets/clock-source.svg)

- Jaringan memperbaiki DS3231 yang terpasang tetapi tidak valid paling banyak sekali per start, dengan jawaban dari start ini yang umurnya kurang dari enam jam.
- Restart dari dashboard mempertahankan jam jaringan. Mati listrik atau crash tidak.
- Station menolak tanggal sebelum hari terbaru yang tersimpan.
- Jawaban server waktu tidak terlindungi: server yang salah, atau seseorang di jaringan yang sama, dapat memberi waktu palsu. DS3231 dengan baterai yang baik melindungi station, jadi pasang jika bisa.
- Halaman memberi peringatan jika jam berbeda lebih dari 10 detik dari website. Pilih **Sinkronkan RTC dari browser** di komputer dengan waktu yang benar, jangan dekat rekaman terjadwal.

**Server waktu lewat USB.** Server tetap `pool.ntp.org`, `time.google.com`, dan `time.cloudflare.com` perlu internet. Station tanpa DS3231 di jaringan tanpa internet perlu server waktu di jaringan itu. Waktunya harus benar. Di **INPUT Serial Monitor** pada 115200 baud dengan **Newline**:

1. Ketik `time-server`.
2. Ketik nama host atau alamat IPv4, misalnya `192.0.2.20`: tanpa port, tanpa path, paling banyak 63 karakter. Baris kosong menghapus server tersimpan.
3. Tunggu `OUTPUT: time_server=saved restart_required=1` atau `time_server=cleared`. `time_server=rejected error=…` mempertahankan pengaturan lama.
4. Restart. OUTPUT menampilkan `[NTP] time server set over USB; the fixed servers are the fallback`, lalu `[Clock] source=ntp` pada station tanpa DS3231.

`[NTP] no answer; starting the time requests again` berarti 15 menit tanpa jawaban.

<a id="gas-flow-meter"></a>

## 6. Flow meter gas

### 6.1 Hubungkan dan pilih

1. Baca slave ID dan baud rate di menu meter. Formatnya 8N1. Periksa jenis tekanan. Untuk LPG, atur densitas dan kompresibilitasnya di meter.
2. Di dashboard, buka **Koneksi meter → Mode meter** dan pilih **Flow meter turbin gas**.
3. Isi nilainya dan pilih **Simpan mode meter**. **Aktif di perangkat** mengonfirmasi mode.
4. Bandingkan flow standar dan total dengan layar meter.

| Pengaturan | Bawaan | Diizinkan |
| --- | --- | --- |
| Slave ID Modbus | 1 | 1 sampai 247 |
| Baud rate | 9600 | 1200, 2400, 4800, 9600 |
| Interval poll | 1000 ms | 1000 sampai 60.000 ms |
| Skala penuh gauge | 50 Nm³/h | 1 sampai 10.000.000 |
| Rollover totalizer | 100.000.000 Nm³ | 1 sampai 1.000.000.000 |

Skala gauge hanya mengubah tampilan. Nilai rollover menentukan konsumsi per jam, dan website harus memakai nilai yang sama (`IOT_GAS_ROLLOVER_NM3`). Sampel berlaku 3,5 detik, jadi interval poll yang lebih panjang menampilkan celah. Board dengan image gas privat tanpa mode tersimpan start di mode gas dengan nilai bawaan. Tetap simpan modenya.

### 6.2 Alarm

Atur di **Mode meter → Alarm flow**. Awalnya semua mati.

| Alarm | Diizinkan | Bawaan |
| --- | --- | --- |
| Tekanan rendah, tekanan tinggi | 0 sampai 50.000 kPa | 0 dan 50.000 |
| Flow standar tinggi | 0 sampai 10.000.000 Nm³/h | 50 |
| Koneksi meter hilang | 3500 sampai 3.600.000 ms tanpa sampel baik | 10.000 ms |
| Sampel berurutan untuk mengubah alarm | 1 sampai 30 | 3 |

Histeresis adalah jarak balik nilai sebelum alarm berakhir.

<a id="gas-records"></a>

### 6.3 Rekaman per jam dan tren

[Gambar 9](#fig-gas-records) menunjukkan tiga jenis data gas.

<a id="fig-gas-records"></a>

![Gambar 9. Sampel gas, rekaman per jam, dan pengirimannya](assets/gas-records.svg)

| Data | Kapan | Disimpan di station |
| --- | --- | --- |
| Sampel live | Sekitar setiap dua detik saat kartu gas di website dibuka | Tidak disimpan |
| Titik tren | Sampel valid pertama dalam 120 detik pertama setiap lima menit | 14 hari |
| Total per jam | Pembacaan baru dalam lima detik setelah jam penuh | 62 hari |

- **Konsumsi per jam** di Ringkasan menampilkan 24 atau 48 jam. Celah berarti rekaman hilang, bukan nol.
- Konsumsi adalah total di akhir dikurangi total di awal jam. Jika salah satunya hilang, jam itu kosong.
- Jika total turun dari atas 90 % ke bawah 10 % nilai rollover, station menghitung rollover. Penurunan lain membuat jam itu kosong.
- Jangan tinggalkan station tanpa pengiriman atau ekspor lebih dari 61 hari.
- Jika flash tidak dapat ditulis, paling banyak enam jam menunggu di RAM. Mati listrik menghilangkannya.

## 7. Jaringan

<a id="connect-to-wi-fi"></a>

### 7.1 Hubungkan ke Wi-Fi

[Gambar 10](#fig-network-states) menunjukkan statusnya.

<a id="fig-network-states"></a>

![Gambar 10. Status koneksi Wi-Fi](assets/network-states.svg)

| Mode | Alamat halaman |
| --- | --- |
| **Access point saja** | Alamat AP, bawaan `192.168.4.1` |
| **Client dengan pemulihan AP** | Alamat dari router. Access point menutup 15 detik setelah tersambung dan kembali jika koneksi hilang |
| **Access point + client** | Kedua alamat |

1. Di dashboard, buka **Perangkat & arsip → Koneksi Wi-Fi** dan pilih **Mode operasi**.
2. Pilih jaringan atau ketik SSID. Hanya 2,4 GHz. **Pindai lagi** dapat memutus halaman sebentar. Nama dengan karakter kontrol tidak ditampilkan.
3. Isi password: 8 sampai 63 karakter atau 64 digit heksadesimal. Kolom kosong mempertahankan password SSID yang sama. Jaringan terbuka punya kotak centang sendiri.
4. Pilih **Simpan pengaturan Wi-Fi**. Perubahan mulai setelah delapan detik.
5. Baca alamat baru di hasil atau di halaman OLED `WI-FI / LORA`, sambungkan ke jaringan itu, dan buka `http://` dengan alamat ini.

- Station tidak meneruskan lalu lintas antara access point dan jaringan client.
- Access point menerima empat perangkat. Di mode gabungan, AP memakai kanal router, jadi ponsel mungkin harus tersambung ulang.
- **Alamat AP / IPv4** boleh alamat privat lain. Jika router memakai subnet yang sama, station memilih alamat lain.
- Setelah gagal, station mencoba lagi setelah 30 detik (PEAP 60 detik). Waktunya berlipat dua sampai 5 menit.
- Halaman tidak terenkripsi. Pakai hanya di jaringan tepercaya.
- Error scan `radio_…`: pindai lagi. Jika berulang, salin baris `[WiFi scan]`.

<a id="enterprise-wi-fi"></a>

### 7.2 Jaringan perusahaan dengan 802.1X (PEAP)

Station mendukung WPA2-Enterprise dengan PEAP dan MSCHAPv2. Sertifikat server RADIUS diperiksa sebelum password dikirim, lihat [Gambar 11](#fig-enterprise-wifi).

<a id="fig-enterprise-wifi"></a>

![Gambar 11. Pemeriksaan login enterprise](assets/enterprise-wifi.svg)

Minta kepada IT nama DNS persis di sertifikat RADIUS dan, untuk CA privat, file root CA. Tanpa nama itu, minta sidik jari SHA-256 sertifikatnya.

1. Sambungkan ke access point station. Login enterprise baru hanya diterima di sana. Jam tidak wajib: tanpa jam, tanggal sertifikat diperiksa terhadap tanggal build firmware.
2. Di **Perangkat & arsip → Koneksi Wi-Fi**, pilih **Client dengan pemulihan AP** atau **Access point + client**, SSID, dan **WPA2-Enterprise · username dan password PEAP**.
3. Pilih satu cara memeriksa server:
   - Di **Pengaturan Wi-Fi lanjutan**, isi **Nama DNS sertifikat RADIUS**. Untuk CA privat, upload juga file PEM-nya, paling besar 4096 byte. Tanpa file, daftar CA publik dipakai.
   - Di atas kolom username, centang **Setujui sertifikat server di station**. Koneksi pertama berhenti sebelum login, lalu Anda menyetujui sertifikatnya seperti di bawah. Anda perlu sidik jari dari IT dan seseorang di station.
4. Isi username dan password.
5. Biarkan **Gunakan username sebagai identitas luar**, kecuali IT memberi nilai lain.
6. Pilih **Simpan pengaturan Wi-Fi** dan baca hasilnya. Login punya waktu 60 detik, alamat 15 detik.

<a id="approve-certificate"></a>

**Menyetujui sertifikat.** Halaman menampilkan **Sertifikat server baru. Koneksi diblokir.** saat koneksi pertama dan **Sertifikat server berubah. Koneksi diblokir.** jika sertifikatnya bukan yang sebelumnya. Password belum dikirim. Password access point diketahui semua orang, jadi persetujuan juga perlu orang di station:

1. Sambungkan ke access point dan cocokkan sidik jari di halaman dengan yang dari IT. Jangan pernah menyetujuinya tanpa IT.
2. Centang **Saya sudah mencocokkan sidik jari dengan IT.** dan pilih **Setujui sertifikat**.
3. OLED menampilkan `APPROVE LOGIN SERVER?` dengan 16 digit pertama sidik jari. Cocokkan dengan halaman.
4. Ketuk USER dalam 60 detik. Station menyimpan sertifikat dan tersambung.

Menahan USER, menunggu, mengubah pengaturan Wi-Fi, atau restart berarti menolak. Tekanan dalam dua detik pertama tidak dihitung. Jika OLED bertanya padahal Anda tidak memilih apa pun di halaman, tahan USER dan beri tahu IT: ada orang lain yang meminta. Station tanpa OLED menolak permintaan ini. Pakai login lewat USB di sana.

Tanpa persetujuan, station mencoba lagi setiap 5 menit dan tersambung sendiri jika server dengan sertifikat tersimpan menjawab. Selama percobaan, halaman tidak menampilkan sertifikat paling lama satu menit. Pertanyaan yang terbuka di OLED tidak terputus.

**Login dengan sidik jari yang diketahui lewat USB.** Password tidak pernah dikirim ke server lain. Matikan file log terminal. Di **INPUT Serial Monitor** pada 115200 baud dengan **Newline**, ketik `wifi-enterprise` dan jawab `SSID`, `Outer identity (Enter = username)`, `Username`, `Password`, dan `RADIUS leaf SHA-256 (64 hex)`. Station tidak menampilkan ketikan Anda. `OUTPUT: enterprise=saved …` mengonfirmasinya. `enterprise=rejected error=…` menyebut kolom yang salah. Setiap pertanyaan menunggu 90 detik. Login ini menggantikan jaringan tersimpan. Mode **Access point saja** menjadi **Access point + client**.

**Periksa sinyal.** Ketik `wifi-scan-ssid` di INPUT yang sama. Baris `[WiFi bench]` menampilkan access point dari SSID tersimpan. Jika tiga scan tidak menemukan apa pun, 2,4 GHz tidak sampai ke tempat ini.

Password dan key disimpan di flash tanpa enkripsi.

| Hasil | Tindakan |
| --- | --- |
| SSID tidak ditemukan | Periksa nama, jarak, dan 2,4 GHz |
| Autentikasi gagal atau ditolak | Periksa username, password, nama server, dan CA dengan IT. Setelah login ditolak, simpan sekali untuk mencoba lagi |
| Sidik jari server gagal diverifikasi di penyimpanan | Sidik jari tersimpan rusak. Halaman tidak dapat menggantinya. Pakai login lewat USB |
| `enterprise_heap_wait` | Memori bebas kurang untuk login. Station mencoba lagi sendiri |
| Tidak ada alamat IP | Tanyakan DHCP dan aturan akses kepada IT |

<a id="no-network"></a>

### 7.3 Tidak ada akses lewat jaringan

Station tetap merekam. Rekaman listrik disimpan 30 hari, rekaman gas 62 hari, dan dikirim saat jaringan kembali. Tanpa DS3231 waktu berlaku 72 jam setelah jawaban terakhir dan hilang saat mati listrik.

1. Datangi station dan cari access point-nya. Access point terbuka selama station tidak punya koneksi.
2. Sambungkan seperti di [bagian 4.1](#open-the-page). Jika alamatnya tidak terbuka, baca alamat di halaman OLED `WI-FI / LORA`. Tanpa OLED, pakai alamat yang ditampilkan ponsel sebagai gateway atau router.
3. Baca hasilnya di **Perangkat & arsip → Koneksi Wi-Fi** dan pakai tabel di [bagian 7.2](#enterprise-wi-fi). Setelah login perusahaan ditolak, station tidak mencoba lagi sampai Anda menyimpan sekali.
4. Jika jaringan tetap tidak ada, unduh file CSV di sini.

**Tersambung, tetapi halaman tidak terbuka.** Access point sedang tertutup, dan jaringan mungkin memisahkan perangkat-perangkatnya. Tanyakan kepada IT, atau matikan router sebentar agar access point terbuka. Lalu simpan mode **Access point + client**.

## 8. Koneksi website

### 8.1 Jalur rekaman

[Gambar 12](#fig-iot-uplink) menunjukkan jalurnya. Rekaman disimpan di flash dulu. Station memajukan posisinya hanya setelah website mengonfirmasi rekaman.

<a id="fig-iot-uplink"></a>

![Gambar 12. Jalur rekaman ke website](assets/iot-uplink.svg)

Station listrik mengirim heartbeat setiap 60 detik dan pembacaan live setiap 10 menit. Station gas mengirim heartbeat setiap 15 detik, atau setiap 10 sampai 60 detik sesuai permintaan website. Selama website menerima nilai live, jarak 45 detik antara heartbeat adalah normal. Setelah gangguan, station mengirim checkpoint 30 hari terakhir, jam gas 62 hari, dan titik tren 14 hari.

<a id="register-a-station"></a>

### 8.2 Daftarkan station

Periksa dulu pembacaan lokal. Website perlu alamat HTTPS akhir tanpa halaman login atau redirect.

1. Di website, tambahkan meter. Pilih `device_id`, `meter_id`, dan kunci profil. Ketiganya tidak dapat diubah nanti.
2. Unduh `iot_credentials.local.h`. Key hanya tampil sekali. Jika hilang, ganti key dan unduh file lagi.
3. Salin file tanpa perubahan ke `firmware/include/`. Git mengabaikannya.
4. Build dan flash station ini ([bagian 3](#building-and-flashing)).
5. Untuk server privat, masukkan endpoint lewat USB ([bagian 8.4](#private-website-endpoint)).
6. Hubungkan Wi-Fi dan periksa jam. `iot.error` di `/api/status` harus menjadi `heartbeat_accepted`, dan kartu website menjadi Connected.
7. Tunggu rekaman berikutnya dan bandingkan dengan layar meter.

| Meter | Kunci profil |
| --- | --- |
| Fort, Habuer | `fort`, `habuer` |
| Acrel ADL400, ACR10R, APM | `acrel-adl400`, `acrel-acr`, `acrel-apm` |
| Schneider PM5100 series, Delivered + Received | `schneider-pm5100-dr` |
| Flow meter turbin gas | `gas-turbine` |

Jangan mendaftarkan `schneider-pm5100` atau `adl400-legacy`. Keduanya hanya agar data lama tetap terbaca.

- ID website (1 sampai 64 huruf, angka, `_` atau `-`, misalnya `plant-a-gas-01`), Device ID board, dan ID LoRa tidak saling terkait.
- Satu image punya satu sumber website. Jika mode meter tersimpan berbeda, station hanya mengirim heartbeat, dan halaman menyebut mode yang harus dipilih.
- Jangan pernah memakai lagi `device_id` untuk meter atau tempat lain. Hanya board pengganti untuk meter yang sama yang memakainya ([bagian 4.7](#replace-a-unit)).
- **Pendaftaran baru sebuah station.** Station mempertahankan posisinya dan tidak mengirim ulang rekaman yang sudah terkirim. Sebelum flash header baru, tunggu sampai `iot.lastAckDay` dan `iot.lastAckSlot` menunjukkan rekaman terbaru. Rekaman tertunda dari profil lain tidak dapat masuk ke kartu baru.
- Jika board hilang, ganti key-nya di website.

<a id="refused-records"></a>

### 8.3 Rekaman yang ditolak

Website dapat menolak rekaman secara permanen, misalnya karena sudah punya data lain untuk kejadian yang sama. Station lalu memasukkan rekaman itu ke daftar, melanjutkan rekaman berikutnya, dan tetap menyimpannya di arsip. Rekaman ditawarkan lagi setelah setiap restart dan setiap empat jam.

- Halaman menampilkan **Website menolak rekaman** dan jumlahnya, paling banyak 16.
- Baca `stored record refused` di OUTPUT dan perbaiki penyebabnya di website.
- Jika daftar penuh, rekaman tersimpan menunggu, dan station mencoba lagi setiap 15 menit. Heartbeat dan tren gas tetap berjalan. Hanya konflik (409) yang memberi tempat, dan hanya setelah rekaman tersimpan lain diterima.
- Station yang kemudian hanya memakai LoRa tidak menawarkan rekaman di daftar ini.

<a id="private-website-endpoint"></a>

### 8.4 Alamat website privat lewat USB

Station dapat memakai alamat HTTPS lain tanpa build baru, misalnya server perusahaan dengan root CA sendiri. Key di image harus terdaftar di server itu.

Anda perlu URL lengkap dan **root CA** dalam format PEM, paling besar 2048 byte. Station menolak sertifikat server. Jika URL berisi alamat IP, sertifikat server harus mencantumkannya.

Di **INPUT Serial Monitor** pada 115200 baud dengan **Newline**:

1. Ketik `website-endpoint`.
2. Ketik URL, misalnya `https://192.0.2.10:8443/api/iot-ingest`. Path harus persis `/api/iot-ingest`.
3. Tempel root CA dengan baris BEGIN dan END, lalu ketik satu baris berisi `.` saja. Untuk server dengan sertifikat publik, cukup tekan Enter.
4. Tunggu `OUTPUT: website=saved trust=private_ca restart_required=1` (atau `trust=public_bundle`).
5. Restart. OUTPUT menampilkan `[IoT] website endpoint set over USB, trust=private CA`.
6. Setelah Wi-Fi tersambung, ketik `website-probe`. `[IoT] probe … http=405` adalah benar: alamat, sertifikat, dan rute berfungsi. `http=0` berarti koneksi gagal.
7. Tunggu heartbeat diterima, karena probe tidak memeriksa key.

Update aplikasi mempertahankan alamat dan CA. `website-endpoint-clear` menghapusnya: setelah `website=cleared restart_required=1` dan restart, alamat dari image dipakai.

| `website=rejected error=` | Tindakan |
| --- | --- |
| `invalid_url`, `iot_endpoint_…`, `endpoint_too_long`, `input_too_long` | Perbaiki URL: `https://`, path persis, kurang dari 256 karakter |
| `website_ca_invalid`, `website_ca_too_long` | Pakai hanya root CA dalam format PEM, paling besar 2048 byte |
| `iot_header_not_compiled`, `iot_binding_invalid`, `iot_bearer_…` | Flash image privat station ini |
| `timeout` | Setiap pertanyaan menunggu 90 detik. Mulai lagi |
| `low_memory`, `website_storage_failed` | Restart dan coba lagi |

`[IoT] stored website endpoint is invalid; using the compiled endpoint` berarti: masukkan lagi.

<a id="website-status"></a>

### 8.5 Status koneksi website

`/api/status` berisi status di `iot.error` dan error heartbeat terakhir di `iot.heartbeatError`. `iot.phase`: 0 mati, 1 idle, 2 mengirim, 3 menunggu coba lagi, 4 terblokir sampai penyebabnya diperbaiki.

| Status | Arti dan tindakan |
| --- | --- |
| `heartbeat_accepted` | Kontak berfungsi |
| `heartbeat_accepted_waiting_for_meter` | Meter tidak menjawab. Periksa bus |
| `heartbeat_accepted_storage_unavailable`, `filesystem_unavailable…` | Penyimpanan tidak ter-mount ([bagian 10.3](#storage-recovery)) |
| `waiting_for_wifi_rtc` | Tidak ada Wi-Fi atau jam valid |
| `waiting_for_meter_mode` | Simpan mode meter |
| `active_meter_profile_mismatch` | Pilih mode yang disebut halaman, atau flash image untuk meter ini |
| `iot_header_not_compiled`, `iot_disabled` | Image tidak punya header website aktif |
| `iot_binding_invalid`, `iot_bearer_…`, `iot_endpoint_…` | Header berubah. Unduh lagi |
| `…_device_unauthorized` | Key diganti atau sumber dihapus. Flash image dengan header baru |
| `…_binding_mismatch` | `meter_id` atau profil berbeda. Pakai header sumber ini |
| `…_401_upstream_protection`, `…_403_upstream_protection` | Proxy atau halaman login yang menjawab. Alamat harus terbuka untuk station |
| `…_redirect_blocked`, `…endpoint_not_found` | Pakai alamat akhir |
| `…cloud_disabled`, `cloud_iot_disabled`, `gas_website_setup_required` | Operator website harus mengaktifkan IoT atau gas |
| `…tls_certificate_rejected` | Periksa jam station, sertifikat server, dan CA tersimpan |
| `…tls_handshake_failed`, `…transport_failed`, `…no_response`, `…server_error` | Gangguan server atau jaringan. Station mencoba lagi |
| `…tls_out_of_memory`, `…http_no_memory` | Memori kurang. Percobaan berikutnya setelah 30 detik. Jika berulang, salin baris `[Heap…]` |
| `local_memory_wait` | Menunggu memori, halaman, atau scan. Normal selama beberapa detik |
| `…rate_limited` | Station menunggu selama yang diminta website, paling lama 15 menit. Pastikan hanya satu station memakai `device_id` ini |
| `…ack_mismatch`, `receipt_id_mismatch`, `…unverified_http_error`, `…unexpected…` | Bukan jawaban sah dari website. Periksa alamat dan proxy |
| `ack_storage_failed`, `refused_list_storage_failed` | Kemajuan tidak tersimpan di flash, jadi rekaman dikirim lagi, setelah 5 detik dan kemudian paling lama setiap 15 menit. Jika berulang, periksa penyimpanan |
| `checkpoint_window_hold` | Jeda upload normal, dari 15 detik sebelum checkpoint listrik sampai 20 detik sesudahnya |
| `clock_ahead_of_website` | Jam lebih cepat dari 240 detik. Perbaiki. Rekaman menunggu |
| `clock_reference_unknown` | Normal setelah start sampai heartbeat berikutnya |
| `stored_record_set_aside`, `event_id_conflict`, `review_binding_or_payload` | Rekaman ditolak ([bagian 8.3](#refused-records)) |
| `heartbeat_binding_or_payload_invalid` | Heartbeat ditolak. Upload menunggu, dicoba lagi setiap 15 menit |
| `archive_window_exceeded`, `gas_archive_window_exceeded` | Gangguan lebih lama dari arsip. Pengiriman lanjut dari rekaman tertua yang tersisa |
| `archive_read_retry`, `archive_lock_busy` | File sibuk. Station mencoba lagi |
| `archive_corrupt_needs_review`, `gas_archive_corrupt_needs_review` | File satu hari rusak. File disimpan, dan hari berikutnya lanjut |
| `power_checkpoint_payload_invalid`, `gas_hourly_payload_invalid` | Satu rekaman di luar batas website dan tetap di station |
| `lora_transport_active` | Start ini memakai LoRa |

OUTPUT menampilkan `[HTTPS]` dan `[Upload]` setiap menit. Di `[Upload]`, `queued` menghitung titik tren yang menunggu, `dropped` yang hilang. `held=1` berarti lima titik tren berturut-turut ditolak dan sisanya ditahan. `ack day` dan `slot` adalah rekaman terakhir yang dikonfirmasi, `waiting` menunjukkan apakah ada lagi yang menunggu. `refused=1` berarti daftar rekaman ditolak penuh, `set_aside` jumlahnya. `bad_days` menghitung hari arsip yang rusak, dan `retry_s` detik sampai percobaan berikutnya.

## 9. LoRa

LoRa mati pada station baru. **Pasang antena sebelum mengaktifkan radio.** Radio bekerja dari 863 sampai 928 MHz. Pakai hanya frekuensi dan daya yang diizinkan di lokasi Anda. Station dan Gateway harus memakai protokol yang sama: **Adaptive-LoRa v7** untuk beberapa station dengan satu Gateway, atau **Energy Station wire v1** yang lebih lama.

<a id="wire-v1"></a>

### 9.1 Energy Station wire v1

1. Di dashboard, buka **Perangkat & arsip → Node LoRa / SX1262**.
2. Isi **ID jaringan** dan **ID gateway** milik Gateway, dan **ID node** yang tidak dipakai station lain.
3. Pilih **Buat key**, atau isi key Gateway (64 karakter heksadesimal). Rahasiakan.
4. Di **Parameter radio dan waktu retry**, pakai nilai Gateway.
5. Centang **Aktifkan radio SX1262** dan pilih **Simpan pengaturan radio**.
6. Tunggu **Sesi sudah dipasangkan**. **Mendengarkan** hanya berarti radio berfungsi. Lalu pilih **Kirim sampel saat ini** dan periksa di Gateway.

| Pengaturan | Bawaan | Diizinkan |
| --- | --- | --- |
| Frekuensi | 915.000 MHz | 863 sampai 928 MHz |
| Bandwidth, SF, coding | 125 kHz, 7, 4:5 | 125, 250 atau 500 kHz, 7 sampai 12, 4:5 sampai 4:8 |
| Daya TX | 14 dBm | 0 sampai 22 dBm |
| Preamble, sync word | 8, 18 | 8 sampai 64, 0 sampai 255 |
| ID jaringan, node, gateway | 1, 2, 1 | Mulai 1. Node dan gateway harus berbeda |
| Interval sampel | 60 s | 30 sampai 3600 s |
| Timeout ACK, retry | 10 s, 2 | 1 sampai 60 s, 0 sampai 4 |

<a id="adaptive-lora"></a>

### 9.2 Adaptive-LoRa v7

Gateway mengirim Beacon dan memberi setiap station slot waktu, lihat [Gambar 13](#fig-adaptive-lora-sequence). Rekaman dienkripsi dan dikonfirmasi.

<a id="fig-adaptive-lora-sequence"></a>

![Gambar 13. Satu giliran Adaptive-LoRa](assets/adaptive-lora-sequence.svg)

**Siapkan station**

1. Di komputer tepercaya, buat file credential dengan `tools/secure_provision.py` dari repository Adaptive-LoRa pada commit `c95ee94`: `--workload application`, batas payload 32 byte, dan profil RF yang disetujui untuk lokasi. Simpan di folder privat di luar repository.
2. Pasang file gateway di Gateway sesuai manualnya. **Jangan pernah meng-upload-nya ke station.** File itu berisi key semua station.
3. Di dashboard, buka **Perangkat & arsip → Adaptive-LoRa v7**. Pilih `client-<id>.csv` station ini dan pilih **Simpan credential**. Tag di halaman sama di semua station dari satu generasi.
4. Pilih **Adaptive-LoRa v7** di **Protokol setelah reset**, dan **kWh live lewat LoRa**: **Mati**, **Hanya saat HTTPS offline**, atau **Selalu**, setiap 10 sampai 1440 menit.
5. Pilih **Simpan protokol**, lalu **Restart perangkat**.
6. **Mencari beacon gateway** berubah menjadi **Tersinkron dengan gateway**.
7. Di Gateway, pasangkan ID node dengan sumber website yang benar. Simpan daftar keduanya.

Untuk menghapus credential, simpan **Energy Station wire v1**, restart, lalu pilih **Hapus credential**.

**Yang dikirim.** Checkpoint 30 hari atau jam gas 62 hari, yang tertua dulu. Titik tren dan sampel live gas tidak lewat LoRa. Rekaman yang diterima baru ada di Gateway. Periksa di website apakah sudah sampai.

**Wi-Fi dan LoRa.** Station memakai satu jalur per start. Dalam giliran LoRa, upload HTTPS dihentikan. Dengan wire v1 tidak. Dengan header website dan jaringan client, station mulai dengan Wi-Fi, selain itu dengan LoRa. Jalur berganti jika selama 10 menit tidak ada heartbeat atau Beacon yang diterima, atau ada rekaman yang menunggu. Setelah kedua jalur gagal berulang, waktu ini menjadi 20, 40, dan 60 menit. Giliran LoRa tanpa Beacon sama sekali selalu berakhir setelah 10 menit. Setelah 60 menit LoRa, station mencoba Wi-Fi. Setiap pergantian adalah restart terkendali yang menunggu rekaman yang dekat dan jam gas yang belum tersimpan.

**Tunggu duty.** Setelah start, station dapat menunggu sampai jatah waktu pancarnya tersedia. Frame dari sebelum restart ikut dihitung. **Lewati tunggu** hanya berfungsi sebelum frame pertama start ini. Centang **Radio ini tidak memancar dalam 60 menit terakhir.** hanya jika itu benar.

**Kode status.** Panel dan `adaptiveLora` di `/api/status` menampilkannya. Status koneksi: `off`, `config_error` (pengaturan ditolak), `radio_error`, `searching`, `online`, atau `stale` (Beacon hilang).

| Kode credential | Arti dan tindakan |
| --- | --- |
| `credential_absent`, `adaptive_credential_required` | Simpan dulu credential client |
| `gateway_credential_refused` | Ini file gateway. Pakai file client |
| `credential_empty`, `credential_format`, `credential_too_large`, `credential_device_length`, `credential_device_corrupt`, `config_length`, `config_corrupt` | File kosong, rusak, atau lebih dari 1024 byte. Ekspor lagi dan jangan diedit |
| `unsupported_schema`, `rf_profile_required`, `rf_profile_missing` | File terlalu lama atau tanpa profil RF. Buat seperti di langkah 1 |
| `invalid_role`, `invalid_network_id`, `invalid_node_id`, `invalid_gateway_id`, `client_id_conflict`, `invalid_hello_interval`, `invalid_frequency`, `invalid_tx_power`, `invalid_antenna_gain`, `invalid_feeder_loss`, `invalid_payload_ceiling`, `invalid_workload`, `synthetic_sample_exceeds_ceiling` | Nilai yang disebut salah. Perbaiki saat membuat credential |
| `station_profile_mismatch` | Bukan client application dengan 32 byte. Pakai opsi langkah 1 |
| `security_invalid_length`, `security_invalid_record`, `security_invalid_public_key`, `security_missing_key`, `security_profile_mismatch` | Bagian key rusak, atau tidak dibuat bersama bagian perangkat |
| `security_invalid_registry` | ID node di luar daftar Gateway (paling banyak 128 station) |
| `rf_profile_unknown`, `rf_profile_revision`, `rf_profile_not_verified` | Firmware ini tidak menerima profil RF tersebut |
| `rf_band_outside_board`, `rf_channel_not_permitted`, `rf_bandwidth_not_permitted` | Frekuensi atau bandwidth tidak diizinkan |
| `rf_hopping_required`, `rf_lbt_required`, `rf_band_filter_required` | Fungsi atau filter yang wajib tidak ada |
| `rf_conducted_power_exceeds_limit`, `rf_eirp_exceeds_limit` | Daya terlalu besar untuk profil dan antena |
| `rf_dwell_exceeds_limit`, `rf_duty_cycle_below_one_packet`, `schedule_gateway_frame_exceeds_access_rule`, `schedule_client_frame_exceeds_access_rule` | Frame lebih panjang dari aturan waktu pancar |
| `schedule_invalid_network` | Jumlah station atau ukuran payload salah |
| `select_wire_v1_first`, `restart_wire_v1_first`, `confirmation_required` | Sebelum menghapus: simpan wire v1, restart, lalu konfirmasi |
| `invalid_lora_stack`, `lora_stack_storage_failed`, `adaptive_storage_failed` | Pilihan salah, atau flash tidak menyimpannya. Simpan lagi |
| `session_floor_unreadable` | Counter sesi tersimpan tidak terbaca, jadi radio tetap mati. Restart. Jika tetap ada, laporkan |

| Kode koneksi | Arti dan tindakan |
| --- | --- |
| `gateway_beacon_timeout` | Tidak ada Beacon dalam periode terakhir. Periksa Gateway, jarak, dan antena |
| `radio_init_failed`, `radio_restart_failed`, `radio_fault` | SX1262 gagal. Restart. Jika berulang, periksa catu daya dan board |
| `radio_watchdog_failed`, `queue_allocation_failed`, `runtime_allocation_failed`, `task_allocation_failed` | Task radio tidak start, biasanya karena memori kurang. Salin baris `[Heap]` |
| `station_requires_client_role` | File tersimpan bukan file client |
| `airtime_write_unclaimed`, `airtime_write_timeout`, `airtime_write_unverified` | Catatan waktu pancar tidak tersimpan di flash, jadi radio tidak mengirim. Restart. Jika berulang, laporkan |
| `airtime_frame_exceeds_budget` | Satu frame lebih panjang dari jatah waktu pancar. Periksa profil RF |
| `alora_waiver_queued` | **Lewati tunggu** diterima |
| `alora_waiver_unavailable`, `attestation_required` | **Lewati tunggu** tidak dapat dipakai saat ini, atau kotaknya belum dicentang |

| Kode pengiriman | Arti dan tindakan |
| --- | --- |
| `cursor_read_retry` | Posisi belum dapat dibaca. Station mencoba lagi |
| `archive_…`, `gas_archive_…` | Seperti di [bagian 8.5](#website-status) |
| `record_time_in_future` | Waktu rekaman berikutnya melewati jam station. Periksa jam |
| `payload_not_admitted` | Gateway menolak ukurannya tiga kali berturut-turut. Station menawarkan satu rekaman tiap 15 menit sampai Gateway menerima ukurannya. Pakai batas payload yang sama di kedua sisi. Tidak perlu restart |
| `payload_too_large` | Rekaman tidak muat dalam satu frame. Station menawarkannya lagi tiap 15 menit dan tidak melewati rekaman apa pun. Periksa versinya |
| `station_status_not_accepted` | Gateway tidak menerima satu pun dari 20 status station sejak start. Rekaman tetap dikirim tanpa status itu. Perbarui Gateway |
| `adaptive_start_failed` | Adaptive-LoRa tidak start. Upload HTTPS tetap berjalan. Baca kode koneksi |

Hasil satu rekaman adalah `accepted`, atau `missing`, `unknown`, atau `inactive` (dikirim lagi setelah 15 detik), atau `not_admitted` atau `too_large`. `skippedInvalid` menghitung rekaman di luar batas website. Rekaman itu tetap di station.

**Belum terbukti pada hardware:** rekaman meter lewat Gateway ke website, meter asli pada station LoRa, dan beberapa station dengan satu Gateway. Lihat [Evidence](REFERENCE.md#evidence).

## 10. Penyimpanan dan pemulihan

### 10.1 Cara pembacaan disimpan

[Gambar 14](#fig-storage-pipeline) menunjukkan jalur checkpoint. Station menulisnya ke memori pengaturan (NVS) dan sistem file (LittleFS), membaca keduanya kembali, dan membandingkannya. Keduanya ada di chip flash yang sama, jadi ekspor data secara rutin.

<a id="fig-storage-pipeline"></a>

![Gambar 14. Jalur pembacaan ke flash](assets/storage-pipeline.svg)

Data gas hanya ada di LittleFS. Jika LittleFS gagal, NVS menyimpan checkpoint hari ini dan satu hari sebelumnya. Setelah itu station menolak hari baru untuk melindungi yang lama.

### 10.2 Setelah mati listrik

[Gambar 15](#fig-power-recovery) menunjukkan proses start. Station memakai salinan valid terbaru dari setiap hari.

<a id="fig-power-recovery"></a>

![Gambar 15. Start setelah mati listrik](assets/power-recovery.svg)

1. Periksa tanggal dan waktu.
2. Periksa penyimpanan: `FS:OK` di halaman OLED `DIAGNOSTICS`. `FS:ERR` juga dapat berarti rekaman belum tersimpan.
3. Periksa rekaman terakhir. Baris selama mati listrik berstatus **Terlewat**.
4. Bandingkan pembacaan live dengan meter.

Pembacaan di RAM atau penulisan yang sedang berjalan dapat hilang. Baterai DS3231 hanya menjaga jam. Jika listrik sering berkedip, pakai UPS dengan waktu tahan yang sudah diukur. Jika pengaturan meter rusak, station berhenti merekam sampai Anda menyimpan lagi mode dan koneksi meter.

<a id="storage-recovery"></a>

### 10.3 Penyimpanan tidak ter-mount

Halaman awal membuka `/storage-recovery` (berlabel Inggris). Dashboard punya fungsi yang sama di **Perangkat & arsip → Penyimpanan dan restart**. **Jangan format dulu.** Mount yang gagal tidak membuktikan bahwa rekaman hilang.

1. Setelah update, tulis kembali dulu image lama ([bagian 3.4](#update-an-installed-station)).
2. Pilih **Retry mount** (dashboard: **Muat ulang**). Ini tidak menghapus apa pun.
3. Jika berhasil, pilih **Restart perangkat** dan berhenti di sini.
4. Jika gagal, pilih **Salin laporan penyimpanan**. Tempel di chat support bersama log boot dan nama sketch terakhir yang di-flash.
5. Jika rekaman penting, salin seluruh flash seperti langkah 4 di [bagian 3.4](#update-an-installed-station). Rahasiakan filenya.
6. Hanya jika Anda menerima kehilangan data, pilih **Format…** (halaman pemulihan: **Format LittleFS…**) dan ketik `FORMAT`.
7. Tunggu hasilnya, lalu pilih **Restart perangkat**. Jika format gagal, ulangi dari langkah 2.

Format menghapus arsip listrik dan gas, titik tren, posisi upload, dan daftar rekaman ditolak. File CA jaringan perusahaan juga terhapus: upload lagi lewat access point ([bagian 7.2](#enterprise-wi-fi)). Pengaturan, password, key, alamat website dengan CA-nya, dan checkpoint di NVS tetap ada.

| Status | Arti |
| --- | --- |
| `mount_failed` | Penyebab tidak diketahui. Ikuti langkah di atas |
| `no_superblock` | Awal sistem file kosong. LittleFS tidak dapat memulihkan apa pun. Format langsung ditawarkan |
| `partition_missing` | Jangan format. Flash tabel partisi yang benar |
| `initialized_blank_partition` | Partisi benar-benar kosong, dan station menyiapkannya |

Dekat rekaman terjadwal, station menolak restart, mount, atau format. Dengan gas meter, station juga menolak restart selama data satu jam penuh belum masuk ke flash, paling lama 10 menit setelah percobaan pertama. Coba lagi setelah satu menit.

**Tanpa halaman,** hanya setelah mount gagal. **Ini menghapus data yang sama.** Reset dengan USER dilepas, tekan USER saat animasi start dan tahan selama lima detik `Hold USER for 5 sec`. Melepas lebih awal membatalkannya.

### 10.4 Penyimpanan penuh atau rusak

Station menghapus hari lama sendiri. File rusak diberi nama dari `.bad` sampai `.bad9`. Jika semua nama terpakai, file rusak terbaru menggantikan `.bad9`. Perekaman tetap berjalan.

| Baris di OUTPUT | Arti |
| --- | --- |
| `[Gas history] newest stored hour … is ahead of the clock …` | Jam salah atau pernah salah. Tidak ada rekaman per jam yang disimpan sampai waktu itu tercapai |
| `[Gas history] UTC hour … cannot be stored (…)` | Rekaman untuk jam ini hilang karena alasan dalam kurung |
| `[Capture] file of day … cannot be read now, trying again` | File sibuk. Hari kosong tidak dibuat |
| `[NVS] stored settings cannot be read …`, error halaman `settings_unreadable` | Memori pengaturan tidak menjawab. Tidak ada pengukuran dan isinya tidak ditimpa. Station restart sendiri, pertama setelah 10 detik, kemudian setelah paling lama 11 menit. Jika tetap muncul, laporkan dan jangan hapus flash |
| `[NVS] WARNING: settings memory nearly full …` | Pengaturan baru, meter tersimpan, atau root CA dapat ditolak. Yang sudah tersimpan tetap ada. Laporkan |

`rtc_recovery_ack_cursor_unverified` saat Anda memundurkan jam: posisi upload belum terbaca. Coba lagi nanti.

## 11. Diagnostik

<a id="diagnostic-console"></a>

### 11.1 Konsol diagnostik

Konsol mengirim request baca satu per satu dan menampilkan setiap byte. **Tes menjeda perekaman.** Jangan tes dekat rekaman terjadwal, dan selalu akhiri dengan **Lanjutkan pengukuran**. Menutup browser tidak melanjutkannya.

Ketik setiap baris di **Input perintah** dan pilih **Jalankan perintah**:

1. Buka **Koneksi meter → Konsol diagnostik** dan ketik `status`. Periksa ID, baud rate, parity, arah, dan pin.
2. Ketik `intermediate`: satu request dengan TX, RX, dan hasil.
3. Ketik `diagnose` untuk tes lengkap: tiga detik mendengarkan, satu probe, semua pembacaan profil, laporan.
4. Tunggu `[REPORT_END]`, lalu pilih **Unduh output**.
5. Pilih **Lanjutkan pengukuran** dan periksa pembacaan live.

Lewat USB, ketik `debug` di **INPUT Serial Monitor** pada 115200 baud dengan **Newline**, lalu perintah yang sama, dan `resume` di akhir. Ini hanya berfungsi di mode meter listrik. `status`, `report`, `help`, `compare`, `plan show`, dan `discoveryreport` tidak menjeda perekaman. Satu baris paling banyak 95 karakter. Perintah pertama memakai sekitar 16 KB memori sampai restart berikutnya.

<a id="diagnostic-results"></a>

| Hasil | Arti dan langkah berikutnya |
| --- | --- |
| `0x00`, `[VALID_RESPONSE]` | ID, fungsi, panjang, dan CRC benar. Bandingkan nilai dengan layar |
| `0x01` sampai `0x04`, `[COMM_VALID_EXCEPTION]` | Meter menjawab tetapi menolak alamatnya. Bus berfungsi. Periksa model |
| `0xE0 WRONG_SLAVE_ID` | Periksa ID dan cari perangkat kedua |
| `0xE1 WRONG_FUNCTION` | Lihat byte RX |
| `0xE2 RESPONSE_TIMEOUT` | Tidak ada jawaban lengkap. Periksa ID, baud rate, parity, arah, A dan B |
| `0xE3 CRC_ERROR` | Jawaban rusak. Periksa baud rate, parity, dan kabel |
| `0xE4 ABORTED` | Tes dihentikan |
| `0xE5 LOCAL_UART_ERROR` | UART station gagal. Bukan kesalahan meter |
| `0xE6 INVALID_FRAME_LENGTH_OR_ECHO` | Panjang salah, atau hanya request sendiri yang kembali. Periksa DE, /RE, dan pengaturan arah |
| `0xE7 RX_OVERFLOW` | Terlalu banyak byte. Cari noise atau master kedua |

Dengan ADL400 dan Schneider, station melewati echo dan memakai jawaban valid sesudahnya. Dengan meter lain, jawaban yang didahului echo ditolak. Batas jawaban 2000 ms untuk meter listrik dan 450 ms untuk meter gas.

**Tidak ada jawaban bukan bukti modul rusak atau tidak ada.** Modul tidak dapat melaporkan bahwa ia mendapat daya. Ukur catu dayanya, atau tes dengan modul yang berfungsi.

<a id="diagnostic-commands"></a>

### 11.2 Perintah

Alamat ditulis heksadesimal seperti yang dikirim di bus. Jangan tambahkan 40001. Angka sesudahnya adalah jumlah word, 1 sampai 3.

| Tujuan | Perintah |
| --- | --- |
| Mendengarkan tanpa mengirim | `basic` atau `listen 5` (1 sampai 30 s) |
| Level di pin RX | `rxcheck` |
| Satu request, semua pembacaan, tes lengkap | `intermediate`, `deeper`, `diagnose` |
| Baca satu alamat, atur probe | `reg 0082 2`, `probe 0058 2` |
| Baca energi sekali, atau berulang | `read`, `poll` |
| Bandingkan urutan word, counter ADL400 | `primary`, `adl400` |
| Profil tes | `profile fort`, atau kunci meter listrik lain dari [bagian 8.2](#register-a-station) |
| Pengaturan serial | `id 1`, `baud 9600`, `parity N`, `stops 1` |
| Pin (RX, TX) dan arah | `pins 40 42`, `direction manual`, `direction auto` |
| Waktu | `timeout 2000` (50 sampai 5000 ms), `interval 2000` (ms), `gap 200` (ms), `settle 100` (µs) |
| Pencarian | `range 1 16`, `bauds 9600 19200`, `parities NEO`, `scanmode current` atau `matrix`, `scan` |
| Survei | `discoverplan 0000:1,0058:2`, `discover`, `discoveryreport` |
| Daftar sendiri, paling banyak 8 pembacaan | `plan clear`, `plan add 0080 1`, `plan show`, lalu `deeper` |
| Konversi | `energy 0082`, `ratios 002C`, `scale 0.001`, `order normal` atau `swap`, `decode on` atau `off` |
| Bandingkan dengan dan tanpa A/B | `check connected`, `check isolated`, `compare` |
| Counter, laporan, stop, selesai | `stats clear`, `report`, `x`, `resume` |

- `rxcheck` menampilkan `[RX_WEAK_BIAS_FOLLOWING]`, `[RX_HIGH_HELD]`, `[RX_LOW_HELD]`, atau `[RX_VARIABLE]`. Hasil ini menjelaskan level di GPIO40 dan tidak mendeteksi modul.
- Jalankan `check connected` dengan A dan B terhubung. Lalu lepas hanya A dan B di modul dan jalankan `check isolated`. Byte tanpa A dan B adalah noise lokal.
- Loopback: matikan daya, lepas kabel TTL modul, dan hubungkan GPIO42 ke GPIO40. Nyalakan dan jalankan `intermediate`. Echo (`0xE6`, profil Fort) adalah hasil yang diharapkan. Lepas jumper sesudahnya.
- **Diagnostik TX/RX mentah** di **Koneksi meter** merekam 12 pertukaran tanpa jeda: **Rekam 12 berikutnya**, lalu **Unduh log mentah**.

<a id="install-fortserialdebug"></a>

### 11.3 Sketch mandiri FortSerialDebug

Sketch di `examples/FortSerialDebug` menguji bus tanpa firmware utama. Sketch ini hanya membaca dan tidak menyimpan apa pun. **Pakai board cadangan.** Tabel partisi lain dapat membuat rekaman station tidak terjangkau.

**PlatformIO,** di **terminal komputer** di folder utama repository: `pio run -d examples/FortSerialDebug -t upload`

**Arduino IDE:**

1. Pilih **Sketch → Include Library → Add .ZIP Library** dan pilih `FortMeter-library-v4.2.0-rc.17.zip` dari rilis, atau salin `firmware/lib/FortMeter` ke folder `libraries` di Sketchbook.
2. Buka `FortSerialDebug.ino`. Pilih board ESP32-S3 dengan flash 8 MB, Arduino ESP32 3.3.11, PSRAM dan **USB CDC On Boot** dinonaktifkan. Upload.

**Jalankan tes.** Pengkabelannya sama dengan [bagian 2.1](#rev-5-wiring). Di **INPUT Serial Monitor** pada 115200 baud dengan **Newline**, ketik `status`. Lalu ketik baris resep dari [`cases/`](../examples/FortSerialDebug/cases) satu per satu, tanpa komentarnya, dan tunggu setiap hasil. Perintahnya ada di bagian 11.2. Resep memakai profil Fort.

| Yang terlihat atau diperlukan | Resep |
| --- | --- |
| Byte tanpa request | `01-passive-rx.txt` |
| Hanya echo, atau tidak ada jawaban | `02-echo-or-no-reply.txt` |
| Baud rate atau parity tidak diketahui | `03-serial-matrix.txt` |
| Exception | `04-register-exception.txt` |
| Lebar register tidak jelas | `05-raw-map-audit.txt` |
| kWh dengan PT dan CT | `06-configured-kwh.txt` |
| Jawaban lambat | `07-timeout-comparison.txt` |
| Urutan word tidak jelas | `08-word-order-comparison.txt` |

<a id="meter-discovery"></a>

### 11.4 Cari meter tak dikenal dan simpan perangkat

[Gambar 16](#fig-meter-discovery) menunjukkan pencariannya. Jawaban tidak membuktikan merek atau arti sebuah register.

<a id="fig-meter-discovery"></a>

![Gambar 16. Pencarian meter tak dikenal](assets/meter-discovery.svg)

1. Buka **Koneksi meter → Pencarian meter dan perangkat tersimpan**.
2. Isi rentang ID yang kecil. Pertahankan format tersimpan, atau pilih **Matrix serial lengkap** (1200 sampai 115200 baud, tiga parity, satu atau dua stop bit). Ini dapat memakan waktu berjam-jam.
3. Periksa **Plan probe FC03**: paling banyak delapan entri `HEX:WORDS`, misalnya `0000:1,0100:2`. Timeout 150 sampai 3000 ms, bawaan 350.
4. Pilih **Mulai pencarian**. Perekaman dijeda. Temuan perlu dua jawaban valid. Exception juga dihitung. **Hentikan pencarian** mengembalikan pembaca tersimpan. Pencarian berakhir setelah empat temuan.
5. Isi **Nama instalasi** dan model, lalu pilih **Simpan temuan ke flash**. Biarkan **Belum diketahui / observasi saja** jika Anda tidak mengenal meternya.
6. Untuk meter yang dikenal, pilih profil produksinya. Konfirmasikan bahwa Anda sudah mencocokkan alamat, urutan word, satuan, dan rasio dengan layar.
7. Pilih **Gunakan untuk pengukuran**. Ini perlu dua jawaban data tanpa exception untuk setiap pembacaan wajib, baud rate yang diizinkan, dan satu stop bit.
8. Pilih **Unduh laporan pengembangan** sebelum pencarian berikutnya, yang mengganti temuan yang belum disimpan.

Meter Acrel ACR dan APM perlu langkah 5 sampai 7 sebelum station merekam. Station menyimpan empat perangkat. Ekspor laporan sebelum menghapus satu perangkat. Perangkat aktif tidak dapat dihapus.

<a id="crash-diagnosis"></a>

### 11.5 Restart tak terduga dan laporan crash

Dashboard menampilkan alasan terakhir di **Perangkat & arsip → Restart dan pemulihan checkpoint**. `/api/crash` memuat delapan yang terakhir.

| Alasan | Arti dan tindakan |
| --- | --- |
| `power_on` | Listrik dinyalakan. Jika tidak ada yang melakukannya, periksa steker dan catu daya |
| `software_restart` | Restart dari halaman atau pergantian jalur |
| `external_pin` | Tombol RST atau adaptor serial USB |
| `brownout`, `power_glitch` | Tegangan catu turun. Ukur 5 V saat berbeban, pakai kabel yang lebih baik. Core dump biasanya tidak ada |
| `panic`, `cpu_lockup` | Kesalahan firmware. Unduh core dump |
| `task_watchdog`, `interrupt_watchdog`, `other_watchdog` | Sebuah task macet. Unduh core dump dan salin OUTPUT |

**Sesi sebelumnya** menampilkan lama menyala dan memori bebas sesaat sebelum restart.

1. Sambungkan ke access point dan buka alamatnya. Lewat jaringan client, station menjawab `ap_required`.
2. Di **Perangkat & arsip → Catatan crash tersimpan**, pilih **Unduh core dump**.
3. OLED menampilkan `DOWNLOAD CORE DUMP?` dan alamat yang meminta. Halaman menampilkan alamat Anda sendiri. **Jika keduanya sama,** ketuk USER dalam 60 detik, lalu halaman mengunduh file-nya. Jika berbeda, atau halaman menyebut OLED menampilkan pertanyaan lain, ada orang lain yang meminta: tahan USER. Menunggu atau restart juga berarti menolak.
4. Rahasiakan filenya, karena dapat memuat password dan key. Berikan hanya kepada orang yang memelihara firmware.
5. Pilih **Hapus catatan crash**. Crash baru menggantikan catatan ini.

Station tanpa OLED menolak unduhan ini. Di sana, baca catatannya lewat USB dengan port COM board. Perintah ini me-restart station, jadi jauhi jam penuh (gas) atau checkpoint (listrik). `$pioPython` diisi seperti di [bagian 3.4](#update-an-installed-station):

```text
& $pioPython -m esptool --chip esp32s3 --port COM5 read-flash 0x7F0000 0x10000 coredump.bin
```

Untuk membacanya Anda perlu `firmware.elf` dari build yang persis sama. Panel menampilkan awal SHA-256-nya. Di **terminal komputer** di folder utama repository:

```text
pip install esp-coredump
esp-coredump info_corefile --core-format raw --core coredump-<elf prefix>.bin firmware/.pio/build/heltec_v3/firmware.elf
~/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-addr2line -pfiaC -e firmware/.pio/build/heltec_v3/firmware.elf <addresses of the panel>
```

Setelah reset task watchdog, task yang macet tercantum di OUTPUT di bawah `did not reset the watchdog`.

Station menampilkan `[Heap]` setiap 60 detik. `min` adalah memori bebas terendah sejak start ([batas](REFERENCE.md#heap-admission)). Dalam giliran LoRa dengan Wi-Fi enterprise, restart station setelah perintah diagnostik, karena memorinya terbatas.

## 12. Pemecahan masalah

[Gambar 17](#fig-troubleshooting) memandu dari gejala ke penyebab. Ubah satu hal setiap kali.

<a id="fig-troubleshooting"></a>

![Gambar 17. Dari gejala ke penyebab](assets/troubleshooting.svg)

| Gejala | Langkah berikutnya |
| --- | --- |
| Halaman tidak terbuka | Baca alamat di halaman OLED `WI-FI / LORA`. Pakai `http://`. [Bagian 7.1](#connect-to-wi-fi) |
| Nilai lama atau HTTP 503 | Memori kurang. Tunggu dan tutup tab lain |
| OLED gelap | Tekan USER sekali |
| **Meter offline**, timeout, error CRC, echo | Periksa ID, baud rate, parity, arah, A dan B. Jalankan `intermediate`. [Bagian 11.1](#diagnostic-results) |
| Meter offline setelah update | Kabel RS485 lama. Ubah ke Rev.5, atau tulis kembali image lama |
| kWh salah | Periksa model, PT, CT, dan halaman layar meter. [Bagian 4.4](#compare-the-reading) |
| Baris **Terlewat**, atau satu jam hilang | Periksa jam, meter, penyimpanan, dan tes pada waktu itu. [Bagian 5.3](#collect-readings), [bagian 6.3](#gas-records) |
| Jam salah atau **RTC belum diatur** | `rtc_not_responding`, `i2c_bus_unavailable`, `i2c_read_failed`: periksa 3,3 V, GND, GPIO6, GPIO7, dan pull-up. Waktu tunggu mulai 5 detik dan berlipat dua sampai 300 detik. [Bagian 5.4](#clock) |
| Penyimpanan tidak ter-mount | Jangan format. [Bagian 10.3](#storage-recovery) |
| Login Wi-Fi perusahaan gagal | [Bagian 7.2](#enterprise-wi-fi) |
| Kartu website tidak Connected, rekaman ditolak | Baca `iot.error`. [Bagian 8.5](#website-status) |
| **Mencari beacon gateway** tidak berakhir | Periksa Gateway, antena, profil RF, dan generasi. [Bagian 9.2](#adaptive-lora) |
| Wire v1 tetap di **Menunggu gateway** | Cocokkan ID, key, dan nilai radio. [Bagian 9.1](#wire-v1) |
| Station restart sendiri | [Bagian 11.5](#crash-diagnosis) |
| Buzzer berbunyi terus | Jenis modul salah. [Bagian 2.1](#rev-5-wiring) |

**Laporan ke support:** versi firmware, model dan pengaturan meter, apa yang Anda ubah, OUTPUT, dan foto layar meter. Hapus password dan key. Jangan pernah mengirim salinan flash, image privat, atau core dump ke chat.

## Lampiran A. API lokal

POST, `/api/storage/inspect`, dan `/api/crash/download` perlu `token` dari jawaban status, yang berubah setiap restart. HTTP 202 berarti perintah masuk antrean. Hasilnya muncul di status.

<a id="integration-map"></a>

### A.1 Dashboard dan rekaman

| Rute | Kegunaan |
| --- | --- |
| `/api/status` | Pembacaan live, jam, jaringan, penyimpanan, dan pengiriman |
| `/api/config` | Simpan koneksi meter listrik |
| `/api/meter-source` | Simpan mode meter, pengaturan gas, dan alarm |
| `/api/scan/start`, `/api/scan/cancel`, `/api/scan/apply` | Cari meter |
| `/api/checkpoints` | Checkpoint, `?day=<day>`, sebagai CSV dengan `&format=csv` |
| `/api/history` | Hari yang tersedia, hari checkpoint dengan `?kind=checkpoints` |
| `/api/export` | CSV interval setengah jam yang lama |
| `/api/diagnostic` | Konsol diagnostik, GET dan POST |
| `/api/uart` | 32 kejadian bus terakhir |
| `/api/trace`, `/api/trace/start`, `/api/trace/stop` | Rekaman mentah |
| `/api/system` | Task, stack, memori, dan entri memori pengaturan |
| `/api/network` | Simpan pengaturan Wi-Fi |
| `/api/network/scan` | Daftar jaringan (GET), mulai scan (POST) |
| `/api/network/approve-peer` | Minta persetujuan sertifikat RADIUS di station, hanya lewat access point |
| `/api/display` | Screensaver OLED dan bunyi start |
| `/api/time`, `/api/mute` | Atur jam, senyapkan alarm |
| `/api/led` | Tidak tersedia di board ini |
| `/api/lora/config`, `/api/lora/control` | Pengaturan, pairing, dan sampel wire v1 |
| `/api/lora/stack` | Pilih protokol LoRa |
| `/api/lora/adaptive/credential`, `/api/lora/adaptive/credential/erase` | Simpan atau hapus credential client |
| `/api/lora/adaptive/airtime/waive` | Lewati tunggu duty, dengan `attestation=SILENT_ONE_WINDOW` |
| `/api/storage/retry`, `/api/storage/format` | Mount lagi, format dengan `confirm=FORMAT` |
| `/api/storage/inspect` | Laporan penyimpanan, hanya saat tidak ter-mount |
| `/api/device/restart` | Restart dengan `confirm=restart` |
| `/api/crash` | Ringkasan crash dan riwayat reset |
| `/api/crash/download`, `/api/crash/erase` | Core dump, hanya lewat access point. Unduhan juga perlu USER |

<a id="discovery-and-named-device-api"></a>

### A.2 Pencarian dan perangkat tersimpan

| Rute | Kegunaan |
| --- | --- |
| `/api/meter-lab` | GET: temuan dan perangkat tersimpan, `download=1` sebagai file. POST: `start`, `save`, `select`, `remove` |
| `/api/meter-lab/stop` | Hentikan pencarian yang berjalan |

<a id="glossary"></a>

## Lampiran B. Istilah

| Istilah | Arti |
| --- | --- |
| AP, client | Access point station, koneksinya ke router |
| CT, PT | Rasio trafo arus dan trafo tegangan |
| Duty | Porsi waktu radio boleh mengirim |
| NVS, LittleFS | Memori pengaturan dan sistem file di flash |
| Nm³ | Volume gas pada kondisi standar (20 °C, 101,325 kPa) |
