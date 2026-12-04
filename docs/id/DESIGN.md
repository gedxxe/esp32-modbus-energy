# Dasar desain firmware

[English](../DESIGN.md) · **Bahasa Indonesia**

Heltec membaca satu sumber RS485 yang dipilih. Core 1 menangani UART, akuisisi, dan penyimpanan. Core 0 melayani dashboard dan menangani OLED, buzzer, serta driver Wi-Fi dan LoRa. Kedua core bertukar snapshot dan perintah lewat antrean. Listrik dan gas memakai catatan penyimpanan dan pengiriman yang terpisah. [Profil meter](METER_PROFILES.md) · [Flow meter](FLOW_METER.md)

Scan memakai transport FC03 read-only yang sama. Panduan operator menjelaskan bukti scan, registry bernama di flash, dan ID sumber checkpoint yang tetap. [Pencarian meter](METER_DISCOVERY.md) · [Referensi lapangan Habuer](HABUER.md)

Versi 3.1.0 memusatkan polling, discovery dan diagnostik mandiri pada library FortMeter yang sama. FortTransport menjalankan transaksi melalui ModbusMaster 2.0.1+fort.1, sehingga parser jeda software v1 tidak lagi menjadi jalur lain yang menafsirkan byte yang sama. Acuannya adalah sketch manual-direction yang dilaporkan berhasil oleh pengguna, dengan detail penerimaan rilis terintegrasi tetap dipisahkan pada [VALIDATION](VALIDATION.md).

[Mode meter](FLOW_METER.md) memiliki bank pengaturan tersendiri. Core 1 mengganti mode pada batas transaksi UART dan memutus kontinuitas listrik sebelum membaca peta lain. Sampel gas memiliki status validitas dan kedaluwarsa tersendiri.

## Sumber register Fort

Gambar PDF halaman 26 memperlihatkan request `01 03 00 58 00 02 45 D8` untuk arus fasa A, dengan contoh `0000 C317` yang berarti 4,9943 A. CRC respons yang tercetak pada tabel tersebut tidak sama dengan perhitungan ulang, sehingga software selalu menghitung CRC dan tidak memakai nilai cetak sebagai pengecualian validasi. Halaman 27–30 diperiksa sebagai tabel rasio serta nilai listrik.

| Alamat PDU | Word | Konversi | Halaman PDF |
| --- | ---: | --- | ---: |
| 0x002C–0x002E | 3 | PT numerator, denominator, CT, uint16 1–9999 | 27 |
| 0x0042–0x0043 | 2 | Tegangan fasa A, uint32 / 10000 V | 28 |
| 0x0058–0x0059 | 2 | Arus fasa A, uint32 / 10000 A | 26, 29 |
| 0x006A–0x006B | 2 | Daya aktif total, int32 / 10000 kW | 29 |
| 0x0080 | 1 | Frekuensi, uint16 / 100 Hz | 30 |
| 0x0082–0x0083 | 2 | Counter impor sekunder, uint32 / 1000 kWh | 30 |
| 0x008A–0x008B | 2 | Float impor primer, kandidat urutan word | 30 |

Kolom panjang energi sekunder tercetak 3 meski nilainya bertipe unsigned long dan memakai dua alamat. V2 membaca dua register sesuai alamat serta sketch yang berhasil, sedangkan diagnostik dapat menguji satu/dua/tiga word secara eksplisit. Integer digabung high word lebih dahulu. Float ditampilkan dalam kandidat ABCD dan CDAB tanpa memilih otomatis berdasarkan angka yang terlihat masuk akal. Hanya kalkulasi energi produksi yang menerapkan CT/PT, satu kali pada counter sekunder.

## UART dan kontrol RS485

![Urutan arah manual](../assets/rtu-timing.svg)

Wiring Rev.5 memakai TX4→DI, RX5←RO dan GPIO41→DE+/RE. ModbusMaster membuang RX lama dari buffer, memanggil preTransmission untuk HIGH serta settling 100 µs, menulis request, menunggu flush UART, kemudian memanggil postTransmission untuk LOW dan settling 100 µs sebelum menerima. Respons lengkap selesai berdasarkan panjang yang diharapkan dalam timeout, tanpa menunggu gap t3.5 yang diamati task.

Default timeout dua detik dan jarak request 200 ms mengikuti acuan. Penantian memberi waktu ke scheduler, watchdog dan pemeriksaan Stop/Resume. Pre-drain serta capture dibatasi agar RX kontinu tidak membuat loop tanpa batas. Pilihan arah otomatis tetap tersedia secara eksplisit dan tidak mengubah GPIO arah saat transaksi.

Patch pada source ModbusMaster menambah timeout runtime, pembatalan kooperatif dan perbaikan inisialisasi, sementara konstruksi request serta loop respons tetap berasal dari library tersebut. Hash upstream/current dan diff disimpan pada provenance. Adapter memeriksa lagi ID, FC03, count, panjang tepat dan CRC. Pemeriksaan exception perlu dilakukan karena upstream 2.0.1 mengembalikan exception sebelum jalur CRC normal. Echo tidak dihapus untuk membuat respons baru, dan input berlebih tidak dapat menjadi energi.

## Penjadwalan dua core

![Kepemilikan task](../assets/architecture.svg)

Core 1 memiliki UART1, ModbusMaster, GPIO arah, Preferences dan mutasi tracker. Core 0 menangani HTTP, tombol/OLED serta PWM buzzer. Perintah dan snapshot dikirim sebagai salinan melalui antrean RTOS. Buffer log mempertahankan 8 KiB terbaru berikut hitungan byte terbuang, sehingga layanan web tidak membaca UART atau NVS langsung. Salinan log untuk web hanya satu dan dijaga mutex: core 1 menunda publikasi ke putaran berikutnya alih-alih menunggu, dan handler HTTP memegang kunci hanya selama ArduinoJson menyalin teks.

Perintah biasa membawa ID, waktu antre serta revisi mode dan divalidasi lagi oleh core 1. Perubahan yang mengganggu akuisisi ditolak jika lebih tua dari sepuluh detik atau berasal dari revisi mode lain. LED/mute/capture dieksekusi pada batas transaksi agar penulisan NVS tidak disengaja terjadi saat mengoleksi respons. Satu putaran menangani maksimal enam kontrol dan enam belas input diagnostik nonaktif.

Stop/Resume memakai mailbox dan generasi pembatalan tersendiri. Hanya core 1 yang mengeluarkan input, tanpa reset antrean lintas core. Input sesudah Resume masuk generasi berikutnya. Pemeriksaan stop juga berjalan saat byte terus datang. Mutex I2C dan filesystem memiliki waktu tunggu terbatas, serta filesystem dilepas sebelum mengirim CSV melalui jaringan. Respons HTTP memakai send nonblocking dalam potongan 1 KiB dengan budget lima detik. Parser request upstream tetap perlu pengujian beban fisik.

## Alur akuisisi dan kualitas interval

Ketika kontak gagal, firmware hanya mencoba probe model tersimpan lalu menunggu tiga detik sebelum mengulang, sehingga tidak langsung menyapu seluruh profil. Kontak yang berhasil membuka polling bertarget dua detik, pembacaan rasio dengan retry/backoff dan nilai pembanding sekitar setiap sepuluh detik. Timeout dapat memperpanjang periode aktual karena target tersebut bersifat kooperatif.

Pada Fort dan Acrel, counter sekunder tetap dibaca ketika rasio invalid, tetapi counter utama dan tracker tidak menerima pengganti tanpa skala. Energi produksi Fort dihitung dengan `uint32 × 0,001 × PT_num / PT_den × CT` dalam double. UTC disimpan pada DS3231, sedangkan WIB diterapkan untuk tampilan, hari serta sembilan interval. Reboot, hilangnya atau berpindahnya sumber waktu, counter turun, perubahan rasio dan gap lebih dari 15 detik memutus kontinuitas. Hanya sampel sah yang boleh diinterpolasi dan interval lengkap tetap tersimpan.

DS3231 yang valid menjadi sumber waktu utama. Setelah station mendapat alamat IP, SNTP ESP-IDF menghubungi server yang ditetapkan di [clock_source.h](../../firmware/include/clock_source.h). Sampel SNTP harus lolos pemeriksaan kalender dan perlindungan hari rekaman. Sampel terakhir maju mengikuti waktu monotonik hingga enam jam, termasuk selama jaringan putus. Jika kedua sumber tidak tersedia, pencatatan dan unggahan HTTPS yang membutuhkan waktu menunggu.

Core 0 menyalin sampel SNTP ke core 1 dan mengatur jam sistem TLS dari sumber yang dipilih. Core 1 dapat memperbaiki DS3231 yang terdeteksi tetapi gagal dalam pemeriksaan osilator atau kalender. Percobaan penulisan hanya dilakukan sekali per boot dengan perlindungan hari rekaman. Hasilnya dicatat dalam log. RTC yang dapat dibaca tetapi mendahului hari terlindungi dibiarkan utuh. Perpindahan sumber menaikkan revisi jam dan memutus pencatatan yang sedang berjalan. Halaman status OLED dan `/api/status` menunjukkan sumber aktif. API juga menampilkan `ntpSyncAgeMs` dengan nilai awal null. Format checkpoint dan catatan per jam tetap berlaku. Server waktu SNTP tidak diautentikasi.

`clock_guard.h` melindungi hari rekaman terlepas dari kesehatan RTC. Timestamp HP antre dikompensasi dalam detik penuh, dibatasi umur sepuluh detik dan diperiksa lagi sebelum ditulis. Rollover otomatis menolak tanggal sebelum hari yang dipertahankan. Rotasi OLED diterapkan sebelum gambar boot dan tidak memengaruhi perhitungan waktu.

Policy `MeterReadings.h` tanpa alokasi dinamis memisahkan transaksi dari penerimaan snapshot bertipe. Parameter wajib berasal dari `MeterProfiles.h`, dengan policy yang sama pada produksi dan diagnostik. Habuer memerlukan empat request terpisah pada 0x0030, 0x0032, 0x0034 dan 0x0035. Dua alamat terakhir bertumpang tindih pada referensi yang berhasil, sehingga tidak digabung menjadi bulk read. Snapshot baru menggantikan data sebelumnya hanya setelah semua pemeriksaan transport dan nilai lolos. Total aktif Habuer adalah UInt32 dikali 0,1 tanpa pembacaan atau pengali CT/PT tambahan. Current, voltage dan power yang belum memiliki register terverifikasi tidak ditanyakan.

Pasangan timestamp dari sumber waktu aktif membatasi request energi yang sebenarnya, bukan seluruh grup. Budget grup 2,5 detik dan aturan admission checkpoint menolak kandidat lambat untuk pencatatan. Snapshot gagal memutus kontinuitas, sementara nilai terakhir yang diterima tetap memiliki umur sampel. Kvarh reaktif tersedia langsung tanpa mengubah schema checkpoint kWh aktif.

## Discovery dan penyimpanan

Enumerator menguji ID/format tersimpan lebih dahulu tanpa duplikasi, dengan pilihan current atau 18 kombinasi. Probe berasal dari descriptor model: Fort 0x0058/dua word, Acrel 0x0064/satu word atau Habuer 0x0030/dua word, lalu diulang setelah kontak sah. Data atau exception ber-CRC sah pada transaksi kedua diperlukan sebelum menjadi hasil. Exception membuktikan komunikasi, bukan ketersediaan register ataupun kebenaran skala. Direction mengikuti setting koneksi dan tidak ada broadcast atau write register meter.

Record koneksi v2 memakai magic baru dengan layout tetap 12 byte. Byte padding sebelumnya menampung direction serta reserved. Record v1 ber-CRC sah mempertahankan ID/baud/parity dan dimigrasikan ke default manual yang telah dikonfirmasi, tanpa mengubah record hari atau LED. Kegagalan menyimpan migrasi dilaporkan sebagai masalah storage.

Checkpoint hari memiliki magic serta CRC. Penggantian CSV memakai file sementara dan backup agar kegagalan tidak sengaja menghapus semua salinan yang dapat dipulihkan. LittleFS tidak pernah melakukan format otomatis. Konfirmasi fisik hanya tersedia setelah mount gagal. Arsip dibatasi pada jendela 31 hari dan salinan CSV dibaca terbatas sebelum lock dilepas untuk transfer jaringan.

## Browser dan diagnostik mandiri

HTTP 202 berarti perintah diterima antrean. Browser menunggu hasil ID yang tepat dari ring delapan completion, sementara Stop/Resume memiliki jalur prioritas. Skema payload melindungi tabel arsip/proses, trace dan event agar respons rusak tidak menjatuhkan halaman. Animasi hanya mereplay timestamp event dengan delay polling/jaringan, bukan mengukur waveform A/B. Persentase core mengambil sampel non-idle pada tick, sedangkan stack high-water merupakan minimum historis.

INO mandiri mengikutsertakan FortDiagnostics dari library yang sama dengan firmware utama. File `diagnostic_engine.h` dan `build-diagnostic.py` dipertahankan sebagai jalur kompatibilitas/provenance yang tidak menduplikasi parser. Arduino IDE memakai ZIP FortMeter yang disertakan agar hook serta lisensinya cocok. Nilai diagnostik hanya RAM dan tidak menjadi data interval produksi. Langkah operator tersedia pada [DIAGNOSTICS](DIAGNOSTICS.md).

## State Wi-Fi dan persistensi

Driver Wi-Fi berjalan di core 0, sedangkan core 1 memvalidasi dan menyimpan payload kredensial v3 779 byte dalam envelope 793 byte yang bergantian pada Preferences `wifi_a`/`wifi_b`. Mode, SSID, kredensial Personal/EAP, batas server opsional, hash CA, IPv4 AP dan CRC16 dikodekan eksplisit agar tidak bergantung padding struct. CRC mendeteksi kerusakan record dan tidak mengenkripsi kredensial. WiFi.persistent(false) mencegah driver membuat konfigurasi persisten kedua di luar kepemilikan core 1.

Perintah jaringan harus lolos guard mode/revisi/umur dan tersimpan sebelum dikirim melalui antrean satu slot ke core 0. Penundaan delapan detik memberi browser waktu membaca hasil HTTP. Kegagalan simpan mempertahankan koneksi, sedangkan record boot rusak menyisakan AP default. Mode AP mempertahankan kredensial client dan endpoint GET tidak mengembalikan password tersimpan.

NetworkPolicy pada network_settings.h menghitung waktu dengan aman terhadap rollover tanpa memanggil driver. Core 0 memeriksa link setiap 250 ms, menjaga AP selama percobaan serta retry, lalu memberi tenggang 15 detik sesudah DHCP berhasil sebelum menonaktifkan AP dalam mode client. Koneksi yang hilang mengembalikan AP dan percobaan diulang setiap 30 detik. Mode AP + client memakai radio bersama, dengan pemeriksaan prefix subnet LAN/AP untuk memilih alamat yang tidak bertabrakan. Timing WLAN, DHCP dan isolasi router tetap memerlukan penerimaan perangkat fisik.

Endpoint diagnostik kini membawa setting sesi aktual serta counter bukti, dan mengikuti koneksi/status produksi ketika maintenance tidak aktif. Kontrol browser terstruktur menyusun perintah yang sama dengan konsol INO. Perbandingan capture juga mewajibkan direction, pin arah dan timing settle/gap sama agar perubahan transport tidak dibaca sebagai perubahan A/B semata. Peta route ke pemilik dan langkah operator tersedia pada [WEB](WEB.md).

## Perubahan jaringan dan jam pada 2.2

Payload v3 aktif mempertahankan field IPv4 AP eksplisit. Record legacy v1 104 byte dan v2 108 byte diimpor sebelum bank baru ada, dengan default v1 sebesar 192.168.4.1. Serialisasi tidak memakai padding struct. AP tetap /24, mendahulukan alamat pilihan dan menghindari tumpang tindih subnet client.

Scan SSID berjalan asinkron pada driver core 0 dengan cache 16 baris yang dipakai web serta OLED. Kredensial persisten tetap milik core 1, dan kedua antarmuka menghasilkan SET_NETWORK yang sama. State machine OledNetworkMenu tidak menyentuh GPIO atau NVS, sehingga perpindahan mode, pemilih jaringan, input ASCII tersamarkan dan tools IP dapat diuji pada host. Repeat tombol dimulai setelah 450 ms dengan langkah 80 ms dan event pelepasan diabaikan setelah repeat agar tidak menambah karakter lagi.

API status membawa UTC perangkat, umur sampel monotonic dan revisi jam. Browser menghitung detik tampilan tanpa menulis RTC dan mempertahankan acuan selama lima menit kecuali sesi/perangkat/validitas waktu berubah. OLED juga memakai umur sampel untuk tampilan, sedangkan tracker hanya menerima pembacaan tervalidasi dari sumber waktu aktif. Halaman event UART dibatasi delapan entri dengan flag more agar catch-up serta gap sequence tetap terlihat.

## Kepemilikan render idle

Preferensi layar memakai record CRC delapan byte tersendiri dan melalui core 1 seperti setting LED. Core 0 mengamati input fisik dan menahan seluruh tekanan bangun sampai guard pelepasan selesai sebelum event debounce bisa menjalankan kontrol monitoring/menu. Policy IdleScreen dapat diuji untuk timeout, nonaktif, bangun dan rollover tanpa periferal.

Artwork disimpan sebagai paket RLE per frame dengan offset tervalidasi. build-oled.py mendekode seluruh 772 frame dan memeriksa gabungan SHA256 mentah sebelum memeriksa/menghasilkan C++, sehingga header referensi tersebar tidak diperlukan saat deployment. Playback memakai satu bitmap kerja 1 KiB, rotasi display dan mutex I2C terbatas yang sudah ada, lalu maju berdasarkan waktu pada target 42 ms. Beban HTTP/I2C dapat melewati frame, sedangkan akuisisi tetap independen dan tidak menerima sampel dari animasi.

## Discovery radio dan penjadwalan HTTP

Discovery Wi-Fi dan association client berbagi radio pada core 0. Scanner menunggu 300 ms setelah persiapan, menunda association yang belum selesai, mencoba ulang penolakan/kegagalan driver setiap 750 ms sampai tiga percobaan serta membatasi scan radio 12 detik dalam operasi total 20 detik. Konfigurasi IDF diinisialisasi nol dan menetapkan dwell aktif 100–200 ms serta dwell kanal utama 50 ms. Completion diterima setelah task event Arduino mengumpulkan hasil, melalui mailbox RTOS satu elemen berisi status dan timestamp. Core 0 menyalin maksimal 16 jaringan terlihat terkuat lalu membebaskan daftar Arduino. Deadline memakai waktu completion, bukan waktu loop HTTP yang mungkin terlambat, dan daftar sebelumnya bertahan saat scan gagal.

Adapter ini mengikuti internal scan Arduino ESP32 3.3.11 yang dipin, sehingga perlu ditinjau ulang saat framework dinaikkan. Inisialisasi field konfigurasi lengkap dan callback menggantikan ketergantungan pada timeout wrapper dwell × 20, dengan satu pemilik storage hasil Arduino. Keberhasilan radio, kelangsungan AP dan kegagalan resource driver tetap membutuhkan penerimaan fisik.

Scheduler browser menserialisasi fetch API sampai seluruh body respons diterima. Deadline delapan detik berlaku setelah request aktif dan tidak menghitung waktu antre. POST mendahului telemetry yang mengantre, sedangkan Stop/Resume diagnostik dapat membatalkan GET aktif tanpa membatalkan POST yang sudah diterima. Pada firmware, koneksi kosong yang menunggu lebih dari 250 ms mengalah saat socket lain tersedia. Parser upstream dan batas writer lima detik tetap berlaku. Perubahan ini menjadwalkan request WebServer satu client tanpa memindahkan akuisisi dari core 1.

## Pemilik animasi browser

FrameAssembler mengonsumsi metadata event tervalidasi tanpa mengurai byte Modbus. Sequence yang terputus, konteks koneksi/pin berbeda dan hasil tanpa event TX-complete ditolak untuk replay. FlowPlayback memiliki antrean visual tetap berupa satu transaksi aktif dan transaksi terbaru yang menunggu. Akumulator RAF membatasi satu langkah frame browser sampai 48 ms agar render yang terlambat tidak membuat paket berpindah mendadak ke ujung. WakeSlider yang diberikan dipakai sebagai visual inert dengan timing presentasi yang terpisah dari timestamp mikrodetik perangkat. State animasi tidak dikirim ke akuisisi atau persistensi.

DeviceClock memakai acuan UTC dan umur sampel dari perangkat. Tiap bagian Counter disimpan selama nilainya tetap, dan waktu lengkap tersedia untuk teknologi bantu. Navigasi memakai tombol native dengan penanda `aria-current`. Polling event dimulai saat **Aktivitas RS485** dibuka. Menutupnya membuang state replay di browser. Stream yang tersembunyi, gagal, atau dimulai ulang juga menghapus replay. Reduced motion menonaktifkan animasi.


## Pipeline checkpoint utama

Pencatat sepuluh titik mentah terpisah dari Tracker interval lama. Aturan penerimaan, kontinuitas serta serialisasi eksplisit berada pada [checkpoint_log.h](../../firmware/include/checkpoint_log.h), sementara main.cpp mengelola bracket dari sumber waktu aktif, prioritas UART, commit NVS/LittleFS serta proyeksi antrean. Web tidak membuat capture. [CHECKPOINTS](CHECKPOINTS.md) menjelaskan format 426 byte, jendela penerimaan, perlindungan pergantian hari serta selisih turunan.


GPIO35 menandakan AP atau station aktif. Buzzer pasif menggunakan LEDC PWM 2,4 kHz. Core 0 mengendalikan bunyi tanpa loop delay saat operasi normal.
