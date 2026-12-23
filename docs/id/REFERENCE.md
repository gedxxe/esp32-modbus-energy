# Referensi teknis Midea Energy Station

[English](../REFERENCE.md) · **Bahasa Indonesia**

<a id="how-to-read-this-reference"></a>

## Cara membaca referensi ini

Referensi ini menjelaskan firmware stasiun Heltec **4.2.0-rc.14**. Gunakan profil meter yang terpasang untuk menafsirkan register dan gunakan protokol radio yang dipilih untuk integrasi gateway. Bukti pengujian pada setiap bagian berlaku untuk sumber dan pengaturan yang disebutkan. Penomoran halaman PDF menghitung sampul sebagai halaman 1. [Gambaran proyek](../../README.id.md) · [Validasi software dan hardware](VALIDATION.md)

[Keputusan desain dan batasan](#design-decisions-and-limitations) · [Profil meter](#meter-profiles) · [Peta register flow meter gas](#gas-flow-meter-register-map) · [Format rekaman](#record-formats) · [Protokol wire LoRa](#lora-wire-protocol) · [LoRa titik ke banyak titik](#lora-point-to-multipoint) · [Payload aplikasi LoRa](#lora-application-payload) · [Protokol Adaptive-LoRa](#adaptive-lora-protocol) · [Serah terima ke pengembang gateway C3](#c3-gateway-handoff)

<a id="design-decisions-and-limitations"></a>

## Keputusan desain dan batasan

Firmware 4.2.0-rc.14 hanya menargetkan `heltec_v3`, yaitu Heltec WiFi LoRa 32 V3.4 dengan ESP32-S3FN8, flash 8 MB, RAM internal, OLED onboard, dan SX1262 high-band. UART1 Rev.5 menggunakan GPIO42 untuk DI, GPIO40 untuk RO, serta GPIO41 untuk DE dan /RE yang disatukan. GPIO47 dan GPIO48 tidak dipakai. DS3231 menggunakan GPIO6 untuk SDA dan GPIO7 untuk SCL. GPIO5 dimulai dalam keadaan HIGH dan memakai LEDC terbalik untuk buzzer aktif-rendah. Boot tidak menunggu USB Serial dan akuisisi dapat berjalan tanpa OLED. [Pin board](../../firmware/lib/FortMeter/src/HeltecBoardPins.h) · [Netlist sinyal](../wiring-netlist.csv)

Heltec membaca satu sumber RS485 yang dipilih. Core 1 menangani UART, akuisisi, dan penyimpanan. Core 0 melayani dashboard dan menangani OLED, buzzer, serta driver Wi-Fi dan LoRa. Kedua core bertukar snapshot dan perintah lewat antrean. Listrik dan gas memakai catatan penyimpanan dan pengiriman yang terpisah. [Profil meter](#meter-profiles) · [Flow meter](#gas-flow-meter-register-map)

Scan memakai transport FC03 read-only yang sama. Panduan pencarian meter menjelaskan bukti scan, registry bernama di flash, dan ID sumber checkpoint yang tetap. [Pencarian meter](MANUAL.md#meter-discovery) · [Referensi lapangan Habuer](#habuer)

Versi 3.1.0 menghentikan parser jeda software v1 dan memusatkan polling, discovery, serta diagnostik mandiri pada FortMeter. FortTransport memakai ModbusMaster 2.0.1+fort.1 secara default dan menyediakan mode FC03 raw terbatas untuk ADL400 dan Schneider.

[Mode meter](#gas-flow-meter-register-map) memiliki bank pengaturan tersendiri. Core 1 mengganti mode pada batas transaksi UART dan memutus kontinuitas listrik sebelum membaca peta lain. Sampel gas memiliki status validitas dan kedaluwarsa tersendiri.

<a id="uart-and-transceiver-state"></a>

### UART dan kontrol RS485


<p align="center"><img src="../assets/modbus-fc03-frame.svg" alt="Byte permintaan dan balasan FC03 untuk alamat 0x0082, beserta CRC dan dekode ABCD." width="920"></p>
<p align="center"><sub><b>Gambar 1.1</b> Contoh pertukaran Fort dengan data sintetis menunjukkan urutan byte, letak CRC, dan cara mendekode dua word menjadi pencacah tak bertanda.</sub></p>

<p align="center"><img src="../assets/rs485-direction-timing.svg" alt="Jejak GPIO41, GPIO42, dan GPIO40 pada sumbu mikrodetik." width="920"></p>
<p align="center"><sub><b>Gambar 1.2</b> Arah transceiver diberi waktu stabil 100 µs sebelum pengiriman dan 100 µs lagi setelah UART selesai mengirim dan transceiver beralih ke mode terima.</sub></p>

<p align="center"><img src="../assets/rtu-timing.svg" alt="Byte permintaan energi Fort dan urutan perubahan arah RS485." width="920"></p>
<p align="center"><sub><b>Gambar 1.3</b> Permintaan FC03 delapan byte dikirim saat driver aktif, kemudian stasiun menunggu balasan hingga batas waktu.</sub></p>


Tabel berikut memperlihatkan susunan byte RTU. Alamat dan jumlah word memakai big-endian, sedangkan CRC16 dikirim dengan byte rendah lebih dahulu. Exception yang sah dapat membuktikan kontak saat discovery, tetapi tidak menghasilkan pengukuran produksi.

| Frame | Isi sesuai urutan pengiriman | Byte |
| --- | --- | ---: |
| Request | Slave ID, `0x03`, alamat awal u16, jumlah word u16, CRC16 | 8 |
| Respons data | Slave ID, `0x03`, jumlah byte `2 × word`, data register, CRC16 | `5 + 2 × word` |
| Respons exception | Slave ID, `0x83`, kode exception, CRC16 | 5 |

Wiring Rev.5 memakai GPIO42→DI, GPIO40←RO dan GPIO41→DE+/RE. ModbusMaster membuang RX lama dari buffer, memanggil preTransmission untuk HIGH serta settling 100 µs, menulis request, menunggu flush UART, kemudian memanggil postTransmission untuk LOW dan settling 100 µs sebelum menerima. Respons lengkap selesai berdasarkan panjang yang diharapkan dalam timeout, tanpa menunggu gap t3.5 yang diamati task.

Default timeout dua detik dan jarak request 200 ms mengikuti acuan. Penantian memberi waktu ke scheduler, watchdog dan pemeriksaan Stop/Resume. Pre-drain serta capture dibatasi agar RX kontinu tidak membuat loop tanpa batas. Pilihan arah otomatis tetap tersedia secara eksplisit dan tidak mengubah GPIO arah saat transaksi.

Patch pada source ModbusMaster menambah timeout runtime, pembatalan kooperatif dan perbaikan inisialisasi, sementara konstruksi request serta loop respons tetap berasal dari library tersebut. Hash upstream/current dan diff disimpan pada provenance. Adapter memeriksa lagi ID, FC03, count, panjang tepat dan CRC. Pemeriksaan exception perlu dilakukan karena upstream 2.0.1 mengembalikan exception sebelum jalur CRC normal. Echo tidak dihapus untuk membuat respons baru, dan input berlebih tidak dapat menjadi energi.

Jalur FC03 raw dapat menunggu frame lain yang cocok setelah noise, echo lokal delapan byte, atau kandidat yang rusak. Echo saja tidak pernah diterima sebagai data meter. Discovery ADL400 menyimpan frame yang lolos validasi sebagai bukti dan mempertahankan burst mentah di trace. Jalur standar ModbusMaster tetap menolak echo dan byte ekstra. Bandingkan capture hanya jika kedua pengujian selesai dengan profil, link, pin arah, settling, dan jeda yang sama. Transceiver tidak memiliki sinyal terpisah untuk keberadaan modul atau kondisi catu daya, sehingga UART yang diam atau hasil pengamatan weak pull tidak membuktikan kondisi modul. [Transport](../../firmware/lib/FortMeter/src/FortTransport.h) · [Provenance ModbusMaster](../../firmware/lib/FortMeter/third_party/ModbusMaster/provenance.json) · [Patch service hook](../../firmware/lib/FortMeter/third_party/ModbusMaster/fort-hooks.patch)

<a id="task-and-lock-model"></a>

### Penjadwalan dua core


<p align="center"><img src="../assets/core-ownership.svg" alt="Pembagian tanggung jawab antara core 0 dan core 1, termasuk antrean dan mutex bersama." width="920"></p>
<p align="center"><sub><b>Gambar 1.4</b> Stasiun memisahkan tanggung jawab perangkat keras dan penyimpanan, serta menyalin data melalui antrean berkapasitas terbatas.</sub></p>

<p align="center"><img src="../assets/architecture.svg" alt="Dua panel tugas ESP32 yang terhubung melalui antrean perintah dan snapshot." width="920"></p>
<p align="center"><sub><b>Gambar 1.5</b> Tugas UI dan akuisisi bertukar perintah dan snapshot melalui antrean RTOS.</sub></p>


Core 1 memiliki UART1, ModbusMaster, GPIO arah, Preferences dan mutasi tracker. Core 0 menangani HTTP, tombol/OLED serta PWM buzzer. Perintah dan snapshot dikirim sebagai salinan melalui antrean RTOS. Buffer log mempertahankan 8 KiB terbaru berikut hitungan byte terbuang, sehingga layanan web tidak membaca UART atau NVS langsung. Salinan log untuk web hanya satu dan dijaga mutex: core 1 menunda publikasi ke putaran berikutnya alih-alih menunggu, dan handler HTTP memegang kunci hanya selama ArduinoJson menyalin teks.

Perintah biasa membawa ID, waktu antre serta revisi mode dan divalidasi lagi oleh core 1. Perubahan yang mengganggu akuisisi ditolak jika lebih tua dari sepuluh detik atau berasal dari revisi mode lain. LED/mute/capture dieksekusi pada batas transaksi agar penulisan NVS tidak disengaja terjadi saat mengoleksi respons. Satu putaran menangani maksimal enam kontrol dan enam belas input diagnostik nonaktif.

Stop/Resume memakai mailbox dan generasi pembatalan tersendiri. Hanya core 1 yang mengeluarkan input, tanpa reset antrean lintas core. Input sesudah Resume masuk generasi berikutnya. Pemeriksaan stop juga berjalan saat byte terus datang. Mutex I2C dan filesystem memiliki waktu tunggu terbatas, serta filesystem dilepas sebelum mengirim CSV melalui jaringan. Respons HTTP memakai send nonblocking dalam potongan 2 × MSS (2872 byte) dengan budget lima detik. Parser request upstream tetap perlu pengujian beban fisik.

<a id="acquisition-and-scheduling"></a>

### Alur akuisisi dan kualitas interval

Ketika kontak gagal, firmware hanya mencoba probe model tersimpan lalu menunggu tiga detik sebelum mengulang, sehingga tidak langsung menyapu seluruh profil. Kontak yang berhasil membuka polling bertarget dua detik, pembacaan rasio dengan retry/backoff dan nilai pembanding sekitar setiap sepuluh detik. Timeout dapat memperpanjang periode aktual karena target tersebut bersifat kooperatif.

Pada Fort dan Acrel, counter sekunder tetap dibaca ketika rasio invalid, tetapi counter utama dan tracker tidak menerima pengganti tanpa skala. Energi produksi Fort dihitung dengan `uint32 × 0,001 × PT_num / PT_den × CT` dalam double. UTC disimpan pada DS3231, sedangkan WIB diterapkan untuk tampilan, hari serta jadwal sepuluh checkpoint dan sembilan interval lama. Reboot, hilangnya atau berpindahnya sumber waktu, counter turun, perubahan rasio dan gap lebih dari 15 detik memutus kontinuitas. Hanya tracker interval lama yang menginterpolasi sampel sah. Interval lengkap tetap tersimpan.

Policy `MeterReadings.h` tanpa alokasi dinamis memisahkan transaksi dari penerimaan snapshot bertipe. Parameter wajib berasal dari `MeterProfiles.h`, dengan policy yang sama pada produksi dan diagnostik. Habuer memerlukan empat request terpisah pada 0x0030, 0x0032, 0x0034 dan 0x0035. Dua alamat terakhir bertumpang tindih pada referensi yang berhasil, sehingga tidak digabung menjadi bulk read. Snapshot baru menggantikan data sebelumnya hanya setelah semua pemeriksaan transport dan nilai lolos. Total aktif Habuer adalah UInt32 dikali 0,1 tanpa pembacaan atau pengali CT/PT tambahan. Current, voltage dan power yang belum memiliki register terverifikasi tidak ditanyakan.

Pasangan timestamp dari sumber waktu aktif membatasi request energi yang sebenarnya, bukan seluruh grup. Budget grup 2,5 detik dan aturan admission checkpoint menolak kandidat lambat untuk pencatatan. Snapshot gagal memutus kontinuitas, sementara nilai terakhir yang diterima tetap memiliki umur sampel. Kvarh reaktif tersedia langsung tanpa mengubah schema checkpoint kWh aktif.

<a id="rtc-counter-conversion-and-continuity"></a>

### RTC, konversi counter, dan kontinuitas


<p align="center"><img src="../assets/energy-decode-pipeline.svg" alt="Alur FC03, dekode ABCD, penskalaan, penerapan rasio, dan validasi snapshot." width="920"></p>
<p align="center"><sub><b>Gambar 1.6</b> Profil menentukan cara dekode dan penskalaan, dan hanya set pembacaan wajib yang lengkap yang menggantikan snapshot yang telah diterima.</sub></p>


DS3231 yang valid menjadi sumber waktu utama. Setelah station mendapat alamat IP, SNTP ESP-IDF menghubungi server yang ditetapkan di [clock_source.h](../../firmware/include/clock_source.h). Sampel SNTP harus lolos pemeriksaan kalender dan perlindungan hari rekaman. Sampel terakhir maju mengikuti waktu monotonik hingga 72 jam, termasuk selama jaringan putus. Waktu itu menghitung kristal; dengan asumsi 40 ppm selisihnya sekitar 10 detik dalam 72 jam, dan ini belum diukur. Saat jawaban berikutnya menggeser waktu, tidak ada catatan gas per jam, slot lima menit, atau checkpoint power yang tersimpan dua kali. Lompatan maju dapat melewatkan satu waktu yang dilompatinya: catatan gas per jam pada lompatan lebih dari dua detik, checkpoint power pada lompatan lebih dari lima detik. Dalam tes host, lompatan 15 detik melewatkan catatan gas pada 16 dari 3.600 detik dalam satu jam, dan lompatan 10 detik pada 11 detik. Restart perangkat lunak yang terkendali, misalnya pergantian jalur kirim atau restart dari dashboard, mempertahankan waktu itu: tepat sebelum restart stasiun menyimpan UTC, umur jawaban NTP, dan timer RTC di memori RTC dengan checksum (`ntp_carry.h`). Start berikutnya memakainya satu kali, hanya setelah reset perangkat lunak yang berlangsung kurang dari lima menit, dan umurnya tetap dihitung dari jawaban NTP yang sebenarnya. DS3231 hanya diperbaiki dari jawaban pada proses yang sedang berjalan dan berumur kurang dari enam jam, tidak pernah dari jawaban yang dibawa. Setelah listrik padam, crash, atau reset watchdog, stasiun menunggu jawaban NTP baru. Jika kedua sumber tidak tersedia, pencatatan dan unggahan HTTPS yang membutuhkan waktu menunggu.

Core 0 menyalin sampel SNTP ke core 1 dan mengatur jam sistem TLS dari sumber yang dipilih. Core 1 dapat memperbaiki DS3231 yang terdeteksi tetapi gagal dalam pemeriksaan osilator atau kalender. Percobaan penulisan hanya dilakukan sekali per boot dengan perlindungan hari rekaman. Hasilnya dicatat dalam log. RTC yang dapat dibaca tetapi mendahului hari terlindungi dibiarkan utuh. Perpindahan sumber menaikkan revisi jam dan memutus pencatatan yang sedang berjalan. Halaman status OLED dan `/api/status` menunjukkan sumber aktif. API juga menampilkan `ntpSyncAgeMs` dengan nilai awal null. Format checkpoint dan catatan per jam tetap berlaku. Server waktu SNTP tidak diautentikasi.

Operator dapat menyimpan satu server waktu tambahan lewat USB ([langkah](MANUAL.md#clock)). `ntp_server.h` menerima nama host atau alamat IPv4 bertitik hingga 63 karakter dan menyimpannya sebagai teks biasa dengan kunci NVS `ntp_server` di namespace `fort`. Jika kunci itu tidak ada, server tidak pernah disetel. SDK menampung tiga server SNTP (`CONFIG_LWIP_SNTP_MAX_SERVERS`), sehingga server yang tersimpan menempati urutan pertama dan server bawaan ketiga tidak dipakai. lwIP tidak menghubungi lagi server yang pernah menjawab dengan stratum 0, yaitu jawaban server yang belum tersinkron. Karena itu, dengan server tersimpan, stasiun memulai ulang SNTP setelah 15 menit tanpa jawaban pertama, atau 15 menit setelah jadwal tiga jam terlewat.

`clock_guard.h` melindungi hari rekaman terlepas dari kesehatan RTC. Timestamp HP antre dikompensasi dalam detik penuh, dibatasi umur sepuluh detik dan diperiksa lagi sebelum ditulis. Rollover otomatis menolak tanggal sebelum hari yang dipertahankan. Rotasi OLED diterapkan sebelum gambar boot dan tidak memengaruhi perhitungan waktu.

<a id="scan-controller"></a>

### Pengendali discovery

Scan terbatas memisahkan kontak FC03 dengan CRC sah dari penerimaan peta produksi. Scan dapat mencoba satu atau dua stop bit dan menyimpan bukti mentah yang dikonfirmasi secara independen di Meter Lab sebelum pemilihan profil.

Enumerator menguji ID/format tersimpan lebih dahulu tanpa duplikasi, dengan pilihan current atau 18 kombinasi. Probe berasal dari descriptor model: lihat tabel masing-masing profil, lalu diulang setelah kontak sah. Data atau exception ber-CRC sah pada transaksi kedua diperlukan sebelum menjadi hasil. Exception membuktikan komunikasi, bukan ketersediaan register ataupun kebenaran skala. Direction mengikuti setting koneksi dan tidak ada broadcast atau write register meter.

<a id="persistence-and-export"></a>

### Persistensi dan ekspor

Record koneksi v2 memakai magic baru dengan layout tetap 12 byte. Byte padding sebelumnya menampung direction serta reserved. Record v1 ber-CRC sah mempertahankan ID/baud/parity dan dimigrasikan ke default manual yang telah dikonfirmasi, tanpa mengubah record hari atau LED. Kegagalan menyimpan migrasi dilaporkan sebagai masalah storage.

Checkpoint hari memiliki magic serta CRC. Penggantian CSV memakai file sementara dan backup agar kegagalan tidak sengaja menghapus semua salinan yang dapat dipulihkan. LittleFS hanya menginisialisasi partisi saat boot jika seluruh byte terbaca sebagai 0xFF. Jika partisi yang berisi data gagal dimount, pemulihan atau konfirmasi eksplisit diperlukan sebelum format. Arsip dibatasi pada jendela 31 hari dan salinan CSV dibaca terbatas sebelum lock dilepas untuk transfer jaringan.

Format melalui dashboard membutuhkan probe mount yang gagal, partisi yang terdeteksi, konfirmasi tertulis `FORMAT`, serta jendela yang aman untuk capture. Konfirmasi fisik pada saat boot tersedia setelah mount gagal. Kedua jalur mempertahankan opsi pemulihan sampai format diminta dengan sengaja.

Discovery dapat mencoba enam baud rate untuk Fort dan lima untuk revisi ADL400 yang dirujuk, masing-masing dengan parity N/E/O. Matriks default 18 format dan 247 ID memiliki 4.446 kandidat. Dengan timeout dua detik untuk setiap request yang diam, seluruh pengujian dapat memakan waktu sekitar tiga jam termasuk jeda. Persempit rentang jika pengaturan diketahui, pertahankan pilihan arah, dan lanjutkan rencana multi-alamat jika probe pertama tidak mendapat respons.

<a id="http-and-browser-delivery"></a>

### HTTP dan browser

`fort::jsonText()` menyalin array karakter ke dokumen ArduinoJson. Pemilik HTTP memeriksa blok heap bebas terbesar setelah membentuk JSON dan menutup socket bila bloknya di bawah 4 KB. Handler menyiarkan `/api/status` melalui chunked transfer dan mengirim array besar seperti `meterProfiles` satu elemen setiap kali. Dashboard gzip terpasang dan writer terbatas turut menjaga ruang heap. [Provenance bundle web](../../web/bundle.json)

HTTP 202 berarti perintah diterima antrean. Browser menunggu hasil ID yang tepat dari ring delapan completion, sementara Stop/Resume memiliki jalur prioritas. Skema payload melindungi tabel arsip/proses, trace dan event agar respons rusak tidak menjatuhkan halaman. Animasi hanya mengelompokkan event yang teramati dengan jeda polling/jaringan dan memutarnya pada linimasa presentasi terpisah, bukan mengukur waveform A/B. Persentase core mengambil sampel non-idle pada tick, sedangkan stack high-water merupakan minimum historis.

<a id="heap-admission"></a>

### Pembagian heap

[Peta memori](MEMORY.md) menunjukkan setiap blok RAM internal dan sisanya untuk permintaan berikut.

Sesi HTTPS, permintaan dashboard yang menyusun JSON atau memeriksa sertifikat, dan pemindaian Wi-Fi adalah pengguna sementara terbesar RAM internal. Masing-masing meminta izin ke `heap_gate.h` sebelum mulai, dan batasnya berupa konstanta di `heap_admission.h`. Sesi dengan CA root privat dapat memakai 27.648 byte, yaitu handshake RSA-4096 ditambah konteks TLS dan klien HTTP. Satu halaman dapat memakai 16.384 byte, dan angka ini masih perkiraan. Halaman hanya dimulai jika 24.576 byte bebas, yaitu puncaknya ditambah satu blok parsing dan 4 KB, karena server web Arduino mengalokasikan dengan `new` dan menghentikan firmware jika gagal. Cadangan 23.296 byte tetap bebas untuk 12 buffer penerima Wi-Fi dinamis dan satu blok parsing server web, karena keduanya tidak dapat meminta izin lebih dulu.

| Permintaan | Heap bebas yang diperlukan | Blok terbesar yang diperlukan |
| --- | --- | --- |
| HTTPS dengan CA root privat | 50.944 | 17.396 |
| HTTPS dengan bundle publik | 53.248 | 28.672 |
| Halaman dashboard saat tidak ada pengiriman | 24.576 | 12.276 |
| Pengiriman CA privat bersama halaman | 67.328 | kedua blok di atas |
| Percobaan darurat, hanya CA root privat | 40.960 | 5.108 |

Jika heap tidak cukup untuk keduanya, pengiriman dan halaman bergantian, dan pihak yang menunggu mendapat giliran berikutnya. Pengiriman tidak dimulai selama pemindaian. Pemindaian menunggu paling lama tiga detik sampai pengiriman yang sedang berjalan selesai lalu dimulai, sehingga pengiriman yang lambat masih dapat bertumpuk sebentar dengan pemindaian. Pengiriman yang belum mendapat izin tidak mengirim apa pun, menunggu dua detik, dan tidak mengubah jeda percobaan jaringan. Setelah 10 menit ditolak, stasiun dengan CA privat mencoba sekali per menit dengan cadangan darurat yang lebih kecil. Selama rekaman tersimpan menunggu, heartbeat memakai paling banyak setiap percobaan kedua, sehingga rekaman tetap terkirim dan kartu tetap **Connected**. Percobaan pertama setelah boot diberikan kepada heartbeat, dan sampel live berhenti sementara sampai izin normal kembali.

Batas heap bebas melindungi task lain. Batas blok hanya mencegah percobaan yang akan berakhir dengan kegagalan alokasi. Allocator melaporkan blok terbesar yang dibulatkan ke bawah ke kelas ukurannya lalu dikurangi 12 byte, sehingga batas blok memakai angka yang tidak bulat. Login PEAP yang dimulai access point saat pengiriman berlangsung tidak dapat meminta izin dan dapat memakai heap pada waktu yang sama. Karena itu, stasiun yang memakai PEAP tidak melayani halaman dashboard selama pengiriman, berapa pun heap yang bebas, dan keduanya bergantian.

Permintaan yang sudah mendapat izin tetapi tetap kehabisan memori diulang setelah 30 detik. Kejadian itu tidak dihitung sebagai kegagalan jaringan karena server tidak terlibat.

Membuka satu file LittleFS dengan fungsi Arduino atau pustaka C memerlukan sekitar 4,7 KB untuk buffernya, dan `LittleFS.exists()` dari Arduino juga membuka file tersebut. Saat heap bebas sedikit, file yang utuh dapat terlihat tidak ada. Karena itu, kode arsip menanyakan status file (`station_files.h`) dan membedakan empat hasil di `archive_file.h`: tidak ada, valid, tidak valid, dan tidak dapat dibaca. File arsip dan kursor pengiriman dibaca dengan fungsi POSIX, yang tidak memerlukan buffer 4.096 byte dan mempertahankan kode galatnya. Hanya file yang tidak valid yang boleh membuat hari dilewati, rekaman jam ditolak, atau file diganti namanya. Jika pemeriksaan isi gagal, file dibaca sekali lagi, karena satu pembacaan dapat mengembalikan byte yang salah tanpa galat.

File yang tidak dapat dibaca dicoba lagi tanpa batas karena penyebabnya dapat hilang sendiri. Satu-satunya pengecualian adalah gangguan flash, yang dilaporkan LittleFS sebagai `EIO` atau `EBADMSG`, atau dengan mengembalikan byte lebih sedikit daripada ukuran file. File yang gagal dengan cara ini sedikitnya lima kali selama sedikitnya satu menit, tanpa pembacaan yang berhasil di antaranya, dianggap tidak valid. Tanpa aturan ini, file tersebut menahan semua rekaman berikutnya dalam alirannya. Saat blok bebas terbesar kurang dari 4.096 byte, kegagalan itu tidak dihitung, karena driver flash dapat memerlukan buffer sementara dan LittleFS juga melaporkan ketiadaannya sebagai `EIO`.

Upload HTTPS menyimpan posisinya dalam dua file 20 byte yang ditulis bergantian (`uplink_cursor.h`). Setiap file berisi hari, slot, nomor urut, hash registrasi website, dan checksum. File dengan nomor urut tertinggi dipakai, meskipun ditulis dengan registrasi sebelumnya, karena rekaman yang sudah terkirim lewat HTTPS ke satu kartu tidak dikirim ke kartu lain. Posisi ini tidak mengetahui rekaman yang dikirim lewat LoRa, sehingga kartu baru juga dapat menerima rekaman tersebut. Sebaliknya, LoRa memakai posisi HTTPS: pemindaiannya melewati setiap checkpoint daya atau rekaman gas per jam yang sudah dikonfirmasi website lewat HTTPS. Penyimpanan berikutnya menulis registrasi yang sekarang. Upload hanya dimulai dari rekaman tersimpan tertua jika tidak ada file dengan posisi yang sah, dan website menjawab rekaman yang sudah dimilikinya dengan 200. Jika hanya file yang lebih baru yang rusak, posisi mundur satu rekaman. Setelah registrasi baru, satu rekaman itu dapat muncul di kedua kartu.

<a id="standalone-arduino-diagnostic"></a>

### Diagnostik Arduino dari library bersama

INO mandiri mengikutsertakan FortDiagnostics dari library yang sama dengan firmware utama. File `diagnostic_engine.h` dan `build-diagnostic.py` dipertahankan sebagai jalur kompatibilitas/provenance yang tidak menduplikasi parser. Arduino IDE memakai ZIP FortMeter yang disertakan agar hook serta lisensinya cocok. Nilai diagnostik hanya RAM dan tidak menjadi data interval produksi. Langkah operator tersedia pada [DIAGNOSTICS](MANUAL.md#diagnostic-console).

<a id="references"></a>

### Acuan teknis

Manual Fort pindaian menetapkan peta register. Sketch pemilik yang dilaporkan bekerja mendasari konfigurasi arah manual. [ModbusMaster v2.0.1](https://github.com/4-20ma/ModbusMaster/tree/v2.0.1) menyediakan implementasi transaksi. Hasil pengujian software dan pekerjaan hardware yang tersisa dicatat pada [Validasi](VALIDATION.md).

<a id="wi-fi-state-and-persistence"></a>

### Status Wi-Fi dan persistensi

Driver Wi-Fi berjalan di core 0, sedangkan core 1 memvalidasi dan menyimpan payload kredensial v3/v4 779 byte dalam envelope 793 byte yang bergantian pada Preferences `wifi_a`/`wifi_b`. Mode, SSID, kredensial Personal/EAP, batas server opsional, hash CA, IPv4 AP dan CRC16 dikodekan eksplisit agar tidak bergantung padding struct. CRC mendeteksi kerusakan record dan tidak mengenkripsi kredensial. WiFi.persistent(false) mencegah driver membuat konfigurasi persisten kedua di luar kepemilikan core 1.

Perintah jaringan harus lolos guard mode/revisi/umur dan tersimpan sebelum dikirim melalui antrean satu slot ke core 0. Penundaan delapan detik memberi browser waktu membaca hasil HTTP. Kegagalan simpan mempertahankan koneksi, sedangkan record boot rusak menyisakan AP default. Mode AP mempertahankan kredensial client dan endpoint GET tidak mengembalikan password tersimpan.

NetworkPolicy pada network_settings.h menghitung waktu dengan aman terhadap rollover tanpa memanggil driver. Core 0 memeriksa link setiap 250 ms, menjaga AP selama percobaan serta retry, lalu memberi tenggang 15 detik sesudah DHCP berhasil sebelum menonaktifkan AP dalam mode client. Koneksi yang hilang mengembalikan AP dan percobaan memakai jeda dasar 30 detik untuk Personal atau 60 detik untuk PEAP. Mode AP + client memakai radio bersama, dengan pemeriksaan prefix subnet LAN/AP untuk memilih alamat yang tidak bertabrakan. Timing WLAN, DHCP dan isolasi router tetap memerlukan penerimaan perangkat fisik.

Endpoint diagnostik kini membawa setting sesi aktual serta counter bukti, dan mengikuti koneksi/status produksi ketika maintenance tidak aktif. Kontrol browser terstruktur menyusun perintah yang sama dengan konsol INO. Perbandingan capture juga mewajibkan direction, pin arah dan timing settle/gap sama agar perubahan transport tidak dibaca sebagai perubahan A/B semata. Peta route ke pemilik dan langkah operator tersedia pada [WEB](MANUAL.md#dashboard-pages).

<a id="network-ui-and-clock-changes-in-22"></a>

### Perubahan jaringan dan jam pada 2.2

Kedua versi aktif mempertahankan field IPv4 AP eksplisit. Record legacy v1 104 byte dan v2 108 byte diimpor sebelum bank baru ada, dengan default v1 sebesar 192.168.4.1. Serialisasi tidak memakai padding struct. AP tetap /24, mendahulukan alamat pilihan dan menghindari tumpang tindih subnet client.

Scan SSID berjalan asinkron pada driver core 0 dengan cache 16 baris yang dipakai web serta OLED. Kredensial persisten tetap milik core 1, dan kedua antarmuka menghasilkan SET_NETWORK yang sama. State machine OledNetworkMenu tidak menyentuh GPIO atau NVS, sehingga perpindahan mode, pemilih jaringan, input ASCII tersamarkan dan tools IP dapat diuji pada host. Repeat tombol dimulai setelah 450 ms dengan langkah 80 ms dan event pelepasan diabaikan setelah repeat agar tidak menambah karakter lagi.

API status membawa UTC perangkat, umur sampel monotonic dan revisi jam. Browser menghitung detik tampilan tanpa menulis RTC dan mempertahankan acuan selama lima menit kecuali sesi/perangkat/validitas waktu berubah. OLED juga memakai umur sampel untuk tampilan, sedangkan tracker hanya menerima pembacaan tervalidasi dari sumber waktu aktif. Halaman event UART dibatasi delapan entri dengan flag more agar catch-up serta gap sequence tetap terlihat.

<a id="idle-rendering-ownership"></a>

### Kepemilikan render idle

Preferensi layar memakai record CRC delapan byte tersendiri dan melalui core 1 seperti setting LED. Core 0 mengamati input fisik dan menahan seluruh tekanan bangun sampai guard pelepasan selesai sebelum event debounce bisa menjalankan kontrol monitoring/menu. Policy IdleScreen dapat diuji untuk timeout, nonaktif, bangun dan rollover tanpa periferal.

Artwork disimpan sebagai paket RLE per frame dengan offset tervalidasi. build-oled.py mendekode seluruh 772 frame dan memeriksa gabungan SHA256 mentah sebelum memeriksa/menghasilkan C++, sehingga header referensi tersebar tidak diperlukan saat deployment. Playback memakai satu bitmap kerja 1 KiB, rotasi display dan mutex I2C terbatas yang sudah ada, lalu maju berdasarkan waktu pada target 42 ms. Beban HTTP/I2C dapat melewati frame, sedangkan akuisisi tetap independen dan tidak menerima sampel dari animasi.

<a id="radio-discovery-and-http-scheduling"></a>

### Discovery radio dan penjadwalan HTTP

Discovery Wi-Fi dan association client berbagi radio pada core 0. Scanner menunggu 300 ms setelah persiapan, menunda association yang belum selesai, mencoba ulang penolakan/kegagalan driver setiap 750 ms sampai tiga percobaan serta membatasi scan radio 12 detik dalam operasi total 20 detik. Konfigurasi IDF diinisialisasi nol dan menetapkan dwell aktif 100 sampai 200 ms serta dwell kanal utama 50 ms. Completion diterima setelah task event Arduino mengumpulkan hasil, melalui mailbox RTOS satu elemen berisi status dan timestamp. Core 0 menyalin maksimal 16 jaringan terlihat terkuat lalu membebaskan daftar Arduino. Deadline memakai waktu completion, bukan waktu loop HTTP yang mungkin terlambat, dan daftar sebelumnya bertahan saat scan gagal.

Adapter ini mengikuti internal scan Arduino ESP32 3.3.11 yang dipin, sehingga perlu ditinjau ulang saat framework dinaikkan. Inisialisasi field konfigurasi lengkap dan callback menggantikan ketergantungan pada timeout wrapper dwell × 20, dengan satu pemilik storage hasil Arduino. Keberhasilan radio, kelangsungan AP dan kegagalan resource driver tetap membutuhkan penerimaan fisik.

Scheduler browser menserialisasi fetch API sampai seluruh body respons diterima. Deadline delapan detik berlaku setelah request aktif dan tidak menghitung waktu antre. POST mendahului telemetry yang mengantre, sedangkan Stop/Resume diagnostik dapat membatalkan GET aktif tanpa membatalkan POST yang sudah diterima. Pada firmware, koneksi kosong yang menunggu lebih dari 250 ms mengalah saat socket lain tersedia. Parser upstream dan batas writer lima detik tetap berlaku. Perubahan ini menjadwalkan request WebServer satu client tanpa memindahkan akuisisi dari core 1.

<a id="browser-animation-ownership"></a>

### Kepemilikan animasi browser

FrameAssembler mengonsumsi metadata event tervalidasi tanpa mengurai byte Modbus. Sequence yang terputus, konteks koneksi/pin berbeda dan hasil tanpa event TX-complete ditolak untuk replay. FlowPlayback memiliki antrean visual tetap berupa satu transaksi aktif dan transaksi terbaru yang menunggu. Akumulator RAF membatasi satu langkah frame browser sampai 48 ms agar render yang terlambat tidak membuat paket berpindah mendadak ke ujung. WakeSlider yang diberikan dipakai sebagai visual inert dengan timing presentasi yang terpisah dari timestamp mikrodetik perangkat. State animasi tidak dikirim ke akuisisi atau persistensi.

DeviceClock memakai acuan UTC dan umur sampel dari perangkat. Tiap bagian Counter disimpan selama nilainya tetap, dan waktu lengkap tersedia untuk teknologi bantu. Navigasi memakai tombol native dengan penanda `aria-current`. Polling event dimulai saat **Aktivitas RS485** dibuka. Menutupnya membuang state replay di browser. Stream yang tersembunyi, gagal, atau dimulai ulang juga menghapus replay. Reduced motion menonaktifkan animasi.

<a id="primary-checkpoint-pipeline"></a>

### Pipeline checkpoint utama

Pencatat sepuluh titik mentah terpisah dari Tracker interval lama. Aturan penerimaan, kontinuitas serta serialisasi eksplisit berada pada [checkpoint_log.h](../../firmware/include/checkpoint_log.h), sementara main.cpp mengelola bracket dari sumber waktu aktif, prioritas UART, commit NVS/LittleFS serta proyeksi antrean. Web tidak membuat capture. [CHECKPOINTS](#record-formats) menjelaskan format schema 3 berukuran 446 byte dan format historis 426 byte, jendela penerimaan, perlindungan pergantian hari serta selisih turunan.

GPIO35 menandakan AP atau station aktif. Buzzer pasif menggunakan LEDC PWM 2,4 kHz. Core 0 mengendalikan bunyi tanpa loop delay saat operasi normal.

<a id="meter-profiles"></a>

## Profil meter


<p align="center"><img src="../assets/meter-profile-matrix.svg" alt="ID profil 0 hingga 7 dengan alamat PDU, encoding, skala, rasio, dan status pemilihan." width="920"></p>
<p align="center"><sub><b>Gambar 2.1</b> Delapan ID profil tetap membedakan peta untuk pencatatan saat ini dari peta yang hanya digunakan untuk membaca arsip.</sub></p>


Stasiun menggunakan FC03 Read Holding Registers untuk setiap permintaan meter. Firmware tidak menulis register, mereset meter, atau mengubah konfigurasinya secara otomatis. Alamat adalah offset PDU mulai dari nol kecuali tabel menyebut nomor workbook mulai dari satu. Satu register berukuran 16 bit dengan byte tinggi lebih dahulu. ABCD menempatkan word tinggi lebih dahulu dan CDAB menukar kedua word. Diagnostik mempertahankan word mentah untuk pembandingan eksplisit `order normal` dan `order swap`. Pastikan revisi perangkat, satuan, urutan word, dan skala cocok dengan halaman LCD yang sesuai. Angka yang terlihat wajar atau CRC yang sah saja belum membuktikan hal-hal tersebut.

Gunakan `double` untuk menghitung kWh kumulatif. Untuk counter energi aktif sekunder, hitung `raw × skala × pembilang PT / penyebut PT × CT` satu kali, dengan rasio 1 sampai 9999. Contohnya, raw Acrel 123456, PT 2 dan CT 40 menghasilkan `123456 × 0,01 × 2 × 40 = 98764,8 kWh`. Total langsung dari meter tidak mendapat pengali trafo tambahan. Pengukuran yang hilang atau ditolak tetap tidak tersedia. Tegangan, arus, serta daya pembanding mengikuti skala register tanpa pengali CT/PT tambahan.

| ID | Kunci | Sumber pencatatan | Syarat produksi |
| ---: | --- | --- | --- |
| 0 | `fort` | Impor sekunder Fort | Dapat dipilih |
| 1 | `adl400-legacy` | ADL400 forward | Khusus arsip |
| 2 | `habuer` | Total langsung Habuer | Dapat dipilih |
| 3 | `acrel-acr` | Kandidat impor primer ACR | Perlu binding perangkat tersimpan terverifikasi |
| 4 | `acrel-apm` | Impor primer APM | Perlu binding perangkat tersimpan terverifikasi |
| 5 | `acrel-adl400` | Total ADL400 | Satu-satunya ADL400 yang dapat dipilih |
| 6 | `schneider-pm5100` | Schneider Delivered-only | Khusus arsip |
| 7 | `schneider-pm5100-dr` | D+R aktif Schneider | Satu-satunya Schneider yang dapat dipilih |

[MeterProfiles.h](../../firmware/lib/FortMeter/src/MeterProfiles.h) menyimpan descriptor register, tipe angka, skala, susunan rasio, batas baud dan label terminal tanpa alokasi dinamis. Akuisisi serta diagnostik memakai descriptor yang sama melalui FortTransport. API status mengirim katalog yang sama ke browser untuk pilihan model dan label register, sehingga tidak ada parser CRC khusus merek yang terpisah.

Struktur Settings di RAM tetap 12 byte, sedangkan konfigurasi eksplisit 16 byte menambahkan ID meter tersimpan serta CRC. Konfigurasi v1/v2 dengan CRC sah dimigrasikan ke Fort dan konfigurasi v2.5 mempertahankan profil Fort/Acrel. Capture memakai schema 3 sebanyak 446 byte dengan ID meter pada setiap baris tercatat. Decoder tetap membaca schema 1/2 berukuran 426 byte, mempertahankan profil asal dan memberi ID inventory nol. Pergantian model atau instalasi memutus kontinuitas serta membersihkan nilai live. Selisih membandingkan ID, profil, serial, rasio dan generasi. [Pencarian meter](MANUAL.md#meter-discovery) menjelaskan record bernama serta alur bukti raw yang terpisah.

Meter tambahan memerlukan ID profil baru, sumber yang diperiksa, descriptor serta pengujian. Jangan mengganti arti ID lama dengan skala atau peta baru karena arsip bergantung pada arti tersebut. Encoding, susunan rasio atau urutan byte baru memerlukan dekoder bertipe serta fixture yang eksplisit, bukan fallback otomatis setelah probe gagal. Kepemilikan core, retry, Wi-Fi, RTC dan jendela checkpoint tetap digunakan bersama. Pengujian native dan browser bukan pengganti penerimaan pada Acrel fisik di pabrik.

Descriptor yang tidak didukung tampil sebagai null dalam katalog. Rencana diagnostik dan discovery memakai descriptor yang sama. Nama FortMeter dan kunci NVS lama tetap kompatibel antarprodusen.

<a id="field-acceptance"></a>

### Penerimaan di lapangan

1. Pilih model yang terpasang, samakan ID, baud, parity dan arah, lalu simpan. Scanner baru mengikuti model tersebut setelah penyimpanan selesai. Upgrade instalasi lama mempertahankan profil Fort.
2. Periksa panel register. Respons sah memenuhi CRC, ID, fungsi, byte count dan panjang frame. Exception sah membuktikan komunikasi, tetapi belum menerima peta register. RX noise, echo dan CRC error tidak membuktikan meter sudah tersambung dengan benar.
3. Jika setting belum diketahui, mulai dengan rentang ID kecil dan **Format tersimpan**. Matrix penuh memakai enam baud rate untuk Fort atau lima untuk ADL400 V1.3, masing-masing dengan N/E/O. Manual Acrel halaman PDF 15 mencantumkan 1200, 2400, 4800, 9600 dan 19200 baud. Paragrafnya menyebut None tetapi menunya mencantumkan None/Odd/Even, sehingga ikuti setting menu aktual. Gunakan ID Modbus standar 1 sampai 247 meskipun batas atas pada tabel menu tidak konsisten.
4. Pada web **Command input**, ketik `status` lalu pilih **Run command**. Ketik `intermediate` secara terpisah dan pilih Run command, lalu gunakan `deeper` untuk plan read-only profil tersebut. Periksa word, rasio, kWh impor dan exception. Bila membutuhkan bantuan, salin hasil **OUTPUT** ke chat dukungan. Label log bukan perintah.
5. Bandingkan kWh dengan halaman LCD yang sesuai dengan basis counter aktif pada waktu yang sama. Cocokkan CT/PT dengan menu serta periksa arus, tegangan dan frekuensi. CRC sah tidak mendeteksi revisi meter. Simpan output raw bila nilainya berbeda faktor sepuluh atau tidak mengikuti LCD.
6. Pilih **Resume measurement**, pastikan model produksi kembali sesuai yang disimpan, lalu tunggu checkpoint terjadwal menjadi Tercatat. Model asal setiap baris tersedia pada tabel checkpoint dan CSV.

<a id="standalone-arduino-diagnostics"></a>

### Diagnostik Arduino mandiri

Lokasi [FortSerialDebug](../../examples/FortSerialDebug/README.id.md) dipertahankan agar kompatibel, tetapi library yang sama mendukung profil yang dapat dipilih. Setelah upload, buka **Arduino IDE Serial Monitor**, pilih **115200 baud** dan **Newline**. Ketik setiap baris berikut pada Serial Monitor **INPUT**, lalu tekan **Enter/Send** untuk masing-masing baris:

```text
profile acrel-adl400
id 1
baud 9600
parity N
status
intermediate
deeper
report
```

ID serta setting serial di atas adalah contoh yang harus disamakan dengan meter aktual. Gunakan `profile fort` untuk Fort. Perintah profil mengatur ulang probe, alamat/skala energi, susunan rasio, raw plan dan baud matrix, tetapi mempertahankan pin serta setting link. Perintah ini tidak menyimpan konfigurasi produksi. `primary` menampilkan unsupported pada ADL400 karena manual tersebut tidak mendokumentasikan register float energi primer. Delapan resep kasus yang sudah ada tetap merupakan contoh Fort kecuali resep secara eksplisit memilih profil lain.

<a id="fort"></a>

### Fort

Gambar PDF halaman 26 memperlihatkan request `01 03 00 58 00 02 45 D8` untuk arus fasa A, dengan contoh `0000 C317` yang berarti 4,9943 A. CRC respons yang tercetak pada tabel tersebut tidak sama dengan perhitungan ulang, sehingga software selalu menghitung CRC dan tidak memakai nilai cetak sebagai pengecualian validasi. Halaman 27 sampai 30 diperiksa sebagai tabel rasio serta nilai listrik.

| Alamat PDU | Word | Konversi | Halaman PDF |
| --- | ---: | --- | ---: |
| 0x002C sampai 0x002E | 3 | PT numerator, denominator, CT, uint16 1 sampai 9999 | 27 |
| 0x0042 sampai 0x0043 | 2 | Tegangan fasa A, uint32 / 10000 V | 28 |
| 0x0058 sampai 0x0059 | 2 | Arus fasa A, uint32 / 10000 A | 26, 29 |
| 0x006A sampai 0x006B | 2 | Daya aktif total, int32 / 10000 kW | 29 |
| 0x0080 | 1 | Frekuensi, uint16 / 100 Hz | 30 |
| 0x0082 sampai 0x0083 | 2 | Counter impor sekunder, uint32 / 1000 kWh | 30 |
| 0x008A sampai 0x008B | 2 | Float impor primer, kandidat urutan word | 30 |

Kolom panjang energi sekunder tercetak 3 meski nilainya bertipe unsigned long dan memakai dua alamat. V2 membaca dua register sesuai alamat serta sketch yang berhasil, sedangkan diagnostik dapat menguji satu/dua/tiga word secara eksplisit. Integer digabung high word lebih dahulu. Float ditampilkan dalam kandidat ABCD dan CDAB tanpa memilih otomatis berdasarkan angka yang terlihat masuk akal. Hanya kalkulasi energi produksi yang menerapkan CT/PT, satu kali pada counter sekunder.

ID 0 (`fort`) merupakan interpretasi default untuk pengaturan lama dan capture schema 1. Probe kontak adalah `0x0058/2`. ESP32 merupakan satu-satunya master RS485 pada sambungan Fort yang terpasang. Manual menunjukkan terminal **58/A** dan **59/B** pada tabel 3 (halaman PDF 7) dan gambar 5 (halaman PDF 9). Terminal **70/COM** merupakan common input switch. [Manual Fort](../../Fort%20Power%20Meter_User%20Manual_compressed.pdf)

<a id="acrel-adl400"></a>

### Acrel ADL400

Jalur pembacaan Heltec mengikuti request diagnostik independen yang diberikan: kontak dan energi memakai FC03 `0x0000/2`, PT `0x008D/1`, dan CT `0x008E/1`. Arus opsional pada `0x0064` tidak lagi menjadi syarat pembacaan energi. UInt32 ABCD /100 dan PT × CT satu kali tetap dipakai. Instalasi lapangan tersebut tetap memerlukan slave 220, 9600 dan 8N1 disimpan pada Pengaturan meter.

Pilih **Acrel ADL400** untuk mencatat total energi aktif. Sumbernya `0x0000`, dibaca sebagai UInt32 ABCD dari dua holding register. Sumber ini diuji di lapangan dan mulai dipakai pada 3.3.0. Gunakan forward `0x000A` dan reverse `0x0014` untuk pembandingan diagnostik. Dashboard menyediakan satu profil ADL400. [Sketch energi pemilik](../references/adl400-energy-field-reference.ino.txt)

Manual V1.3 memiliki 27 halaman PDF, dengan nomor halaman PDF empat lebih tinggi dari nomor cetak. Tabel halaman PDF 16 memberi catatan kVarh pada blok energi reaktif, sementara blok energi aktif tidak mencantumkan satuannya. [Manual ADL400 T1.4 dari produsen](https://www.acrel.ng/uploads/file/20240819/adl400-installation-and-operation-instruction.pdf), tabel 8, memperjelas bahwa blok energi aktif alamat rendah adalah UINT32 dengan resolusi 0,01 kWh dan memerlukan PT×CT satu kali. Dokumen tersebut dipakai sebagai pemeriksaan silang, bukan pengganti revisi milik pengguna. Resolusi daya dan register float pada revisi ADL400/MID yang lebih baru berbeda, sehingga profil ini tidak mengklaim mendukung seluruh varian ADL400, ADL400-D, MID atau ADL400W.

<a id="findings-and-cause"></a>

#### Temuan dan koreksi

Reader sebelumnya memakai forward `0x000A`, sementara raw 9798 yang dikonfirmasi scan berasal dari total `0x0000`. Jadi reader dapat menanyakan kuantitas berbeda dari pengujian yang berhasil. Skala energi 0,01 dan rumus PT/CT sebelumnya sudah benar. Tidak ada dasar untuk menyebut CRC rusak atau menambahkan faktor koreksi. Power `0x016A` pada reader lama memang tercantum dalam manual V1.3, tetapi pengujian lapangan memakai blok integer rendah `0x006A` dan float `0x53xx`. Reader baru mengikuti alamat hasil scan tersebut.

Pengujian pada DevKit sebelumnya memakai **ID 220, 9600, 8N1**, TX17, RX18 dan GPIO16 ke DE-/RE. ID 220 tetap konfigurasi per meter, bukan default seluruh ADL400. Atur ID aktual pada Meter setup. Scan rentang 1 sampai 16 tidak akan menemukan 220, dan scan tidak diperlukan jika alamat sudah diketahui.

<a id="final-production-descriptors"></a>

#### Mapping produksi


<p align="center"><img src="../assets/wiring-acrel-adl400.svg" alt="Wiring Rev.5 dengan DS3231, buzzer, RS485 manual, dan terminal ADL400 A1 dan B1." width="920"></p>
<p align="center"><sub><b>Gambar 2.2</b> Kabel stasiun Rev.5 menghubungkan jalur RS485 A dan B ke terminal meter ADL400 21/A1 dan 22/B1.</sub></p>


Semua request FC03 memakai alamat heksadesimal tanpa offset 40001. Float32 memakai dua register **ABCD**, berdasarkan hasil scan voltage/frequency serta tabel float manual. CT/PT tidak diterapkan pada nilai listrik.

| Parameter | Alamat | Register | Dekode | Halaman PDF |
| --- | --- | --- | --- | ---: |
| Probe kontak | `0x0000` | 2 | UInt32 ABCD × 0,01 kWh | 16 |
| Total energi aktif | `0x0000` | 2 | UInt32 ABCD × 0,01 kWh, lalu PT × CT sekali | 16 |
| PT / CT | `0x008D` / `0x008E` | 1 per request independen | UInt16 PT dan CT, keduanya 1 sampai 9999 | 18 |
| Voltage A | `0x5300` | 2 | Float32 ABCD, V | 22 |
| Current A | `0x530C` | 2 | Float32 ABCD, A | 22 |
| Total active power | `0x006A` | 1 | Int16 × 0,001 kW | 17 |
| Total PF | `0x5330` | 2 | Float32 ABCD | 23 |
| Frequency | `0x5332` | 2 | Float32 ABCD, Hz | 23 |

Halaman PDF 16 sampai 19 dan 22 sampai 23 pada [manual lokal](../../Acrel%20ADL400%20Manual.pdf) sudah diperiksa secara visual. Panjang 4 pada tabel adalah byte, berarti dua register. Halaman 17 mencetak kWh di sebelah active power, yang tidak konsisten secara dimensi. Descriptor power rendah menggunakan 0,001 kW sesuai kuantitas dan blok power kW yang terpisah. Nilai power terkalibrasi belum disertakan dalam hasil scan, sehingga kecocokan power tetap perlu dibandingkan dengan LCD. Float power `0x5318`, reactive power `0x5320` dan apparent power `0x5328` dicetak sebagai pembanding raw tanpa mengarang skalanya.

Nilai PF opsional memiliki umur sendiri dan tidak menjadi syarat energi. Pembandingan ADL400 menampilkan kandidat Float32 dua word dalam ABCD dan CDAB pada `0x5300`, `0x530C`, `0x5318`, `0x5320`, `0x5328`, `0x5330`, dan `0x5332`. Tiga pengukuran daya total (aktif, reaktif, dan semu) pada peta float tetap berupa diagnostik mentah karena scan belum menetapkan skala tekniknya.

<a id="energy-calculation-and-the-lcd-difference"></a>

#### Perhitungan energi

```text
raw = (uint32_t(highWord) << 16) | lowWord
energi_sekunder = double(raw) / 100.0
energi_kWh = energi_sekunder × PT × CT
9798 / 100 × 1 × 80 = 7838,40 kWh
```

LCD referensi menunjukkan 7838,9 kWh. Pada PT 1 dan CT 80, satu raw count setara **0,8 kWh**, sehingga selisih 0,5 kWh lebih kecil dari satu langkah counter. Kuantisasi, waktu baca berurutan atau halaman counter berbeda dapat menjelaskan selisih sebesar ini, tetapi data belum mengisolasi satu penyebab. Tidak ada offset, gain tambahan atau pemaksaan hasil menjadi 7838,9. Reverse dicatat sesuai respons, bukan diasumsikan nol.

Word digabung sebelum scaling. Nilai register sekunder di API adalah 97,98 kWh, sementara counter utama menerima 7838,40 kWh. `profiles::primaryEnergy` menerapkan PT/CT sekali. Checkpoint menerima raw UInt32 beserta metadata rasio dan menghitung hasil yang sama, bukan mengalikan ulang angka API yang sudah diskalakan. Browser tidak menambahkan pengali energi.

<a id="use-the-existing-firmware-website"></a>

#### Cara memakai

1. Pilih **Acrel ADL400** pada **Meter setup**, isi ID aktual dan serial, lalu simpan. Untuk instalasi yang dilaporkan gunakan 220, 9600 dan parity N. Tidak ada penulisan setting meter.
2. Overview menampilkan **Total energi aktif**. Panel register menunjukkan `0x0000` serta nilai sekunder, sedangkan counter utama sudah mencakup PT/CT. Voltage dan frequency memakai float hasil scan.
3. Untuk pembandingan lengkap, buka **Diagnostic console**, pilih preset **Pembandingan energi ADL400**, lalu tekan **Run command**. Ini investigasi aktif read-only sehingga pencatatan dijeda sampai **Resume measurement**. Diagnostik bukan syarat memilih sumber energi.

Atau ketik setiap baris berikut pada **web Command input + Run command** setelah masuk diagnostik, satu baris per klik. Pada INO mandiri gunakan **Arduino IDE Serial Monitor INPUT, 115200 baud, Newline, lalu Enter/Send** per baris. Ini bukan perintah terminal komputer.

```text
profile acrel-adl400
id 220
baud 9600
parity N
read
adl400
resume
```

`read` memakai jalur energi produksi. `adl400` menjalankan satu report terbatas yang membaca PT/CT sebelum dan sesudah counter, total/forward/reverse/reaktif UInt32, energi sekunder dan hasil rasio, langkah counter, waktu baca serta tujuh pembanding float ABCD/CDAB. Bila rasio gagal atau berubah, hasil scaled tidak dicetak. Register gagal dilaporkan unavailable, bukan nol. Report menyatakan bahwa pembacaan berurutan, bukan serentak dengan LCD. Stop tetap dilayani melalui hook transport. Report ini tidak dicetak berulang dalam polling normal.

Counter reaktif `0x001E` dicetak dalam kvarh dengan interpretasi rasio yang sama, tanpa menambah seri checkpoint. Perintah `reg 0000 2`, `reg 000A 2`, `reg 0014 2`, `reg 001E 2`, `reg 008D 2` atau `reg 5300 2` dapat dimasukkan pada input perangkat yang sama. Salin **OUTPUT** ke support hanya bila ingin membagikan hasil, bukan mengetik label output sebagai perintah.

<a id="compatibility-and-evidence"></a>

#### Kompatibilitas

ID internal historis 1 mempertahankan arti energi forward dan konversi lama untuk arsip. ID ini disembunyikan dari pilihan dan tidak dapat diaktifkan sebagai binding produksi tersimpan. ADL400 saat ini menggunakan ID internal tetap 5 dengan public key `acrel-adl400` yang sama. Konfigurasi aktif lama otomatis diperbarui tanpa mengubah slave ID, baud, parity atau direction. Binding nama lama dilepas agar tidak diklaim memverifikasi counter baru, tetapi record registry dan capture tetap dipertahankan. Perubahan sumber memutus kontinuitas tanpa menulis ulang rekaman yang sudah lengkap. Tidak ada opsi sumber ADL400 tambahan.

Mapping Fort dan Habuer tetap, tanpa parser Modbus baru, perubahan Wi-Fi, jadwal checkpoint atau schema flash. Tes host mereplay frame valid untuk ID 220 melalui library ModbusMaster sebenarnya dan memeriksa 7838,40 kWh, dekode float, rasio berubah, reverse nol/nonzero, gagal tanpa fallback, migrasi konfigurasi serta round trip checkpoint. Tes web menggunakan byte gzip sebenarnya dan memastikan hanya satu pilihan ADL400.

Hasil scan fisik pengguna diterima sebagai referensi. Firmware terintegrasi ini belum dihubungkan ke meter tersebut dalam pengujian lokal. Penerimaan hardware yang tersisa adalah menjalankan firmware baru dan membandingkan halaman LCD yang sama pada waktu berdekatan, termasuk total, forward dan reverse. Ini tidak meminta pengulangan investigasi wiring atau perubahan terhadap finding scan.

<a id="additional-diagnostic-and-uart-parser-hardening-post-merge-audit"></a>

#### Audit tambahan sesudah merge

- Preset diagnosis mendalam ADL400 sekarang membaca PT `0x008D/1` dan CT `0x008E/1` melalui dua permintaan FC03 terpisah. Ini sama dengan sketch referensi dan jalur produksi, bukan `0x008D/2` sekaligus.
- Echo delapan byte dari TX tetap **tidak dianggap respons meter**. Parser ADL400 kini tetap menunggu respons terpisah yang lolos ID, function, panjang data, dan CRC setelah echo. Uji sintetis mencakup echo saja (gagal), echo lalu respons valid (berhasil), CRC salah (gagal), dan frame CRC salah lalu respons valid (berhasil).
- Perubahan ini tidak membuktikan komunikasi dengan meter fisik. ID 220 adalah pengaturan meter yang pernah dites, bukan nilai default semua ADL400. Jalur ModbusMaster Fort/Habuer tidak berubah.
- Discovery menyimpan frame respons yang lolos CRC, bukan seluruh burst dengan noise/echo di depan. RX mentah tetap terlihat pada diagnostik. Tes sintetis ID 220 memverifikasi bukti meter tersimpan tetap valid ketika setiap respons didahului echo delapan byte.

ID 1 mempertahankan descriptor historis tambahan dari V1.3 berikut. Riwayat beku opsional pada meter terpisah dari checkpoint stasiun dan tidak diimpor atau dikonfigurasi. Peta yang diberikan tidak mendokumentasikan register energi primer berbentuk float, sehingga `primary` menyatakan profil ini tidak mendukung pembacaan tersebut.

| Pembacaan historis atau diagnostik | PDU | Word | Dekoder dan skala | Halaman PDF |
| --- | --- | ---: | --- | ---: |
| Energi aktif forward (ID 1) | `0x000A` | 2 | UInt32 ABCD × 0.01 kWh | 16 |
| Energi aktif reverse | `0x0014` | 2 | UInt32 ABCD × 0.01 kWh | 16 |
| Energi reaktif | `0x001E` | 2 | UInt32 ABCD × 0.01 kvarh | 16 |
| Kontak/arus lama | `0x0064` | 1 | UInt16 × 0.01 A | 17 |
| Tegangan fasa A lama | `0x0061` | 1 | UInt16 × 0.1 V | 17 |
| Daya aktif total lama | `0x016A` | 2 | Int32 ABCD × 0.0001 kW | 19 |
| Frekuensi lama | `0x0077` | 1 | UInt16 × 0.01 Hz | 17 |

Untuk Rev.5, sambungkan GPIO42 ke DI, GPIO40 menerima RO, dan GPIO41 ke DE serta /RE yang disatukan. Callback arah memberi waktu settling 100 µs sebelum TX dan sesudah beralih ke RX. Modul yang dibeli sudah dikonfirmasi kompatibel dengan TTL 3,3 V ESP32.

Untuk Acrel ADL400 V1.3, sambungkan A transceiver ke **21/A1** dan B ke **22/B1**, sesuai gambar 7 pada halaman PDF 9. Terminal **17/Ep+ dan 18/Ep− adalah keluaran pulsa**, bukan RS485. Gambar komunikasi tidak menyediakan terminal ground RS485. Fort tetap memakai **58/A dan 59/B**, sedangkan 70/COM adalah common input switch. Penjelasan ini hanya membahas terminal sinyal, bukan rangkaian mains atau CT meter. [Netlist Acrel](../wiring-acrel-adl400.csv) mencatat sambungan periferal lainnya.

<a id="acrel-acr-and-apm"></a>

### Acrel ACR dan APM

Pilih profil ACR10R-DxxTE atau APM800/801/810. Verifikasi dan ikat perangkat yang terpasang sebelum pencatatan, lalu cocokkan sumber kWh dengan tampilan meter. ID 3 (`acrel-acr`) dan 4 (`acrel-apm`) ditambahkan pada 3.2.0 tanpa mengganti ID lama 0 sampai 2. Kedua profil hanya membaca melalui FC03.

<a id="what-the-supplied-manuals-establish"></a>

#### Perbedaan manual yang ditangani

[Manual ACR](../../Acrel%20ACR%20Modbus.pdf) berlaku untuk ACR10R-DxxTE. Halaman PDF 14 sampai 15 (cetak 11 sampai 12) menyebut energi Float32 primer pada `0x0047`, tetapi tidak menjelaskan unit energi dan urutan word. Profil ini adalah kandidat ABCD dengan unit kWh/kvarh, sehingga perlu pembandingan dengan LCD sebelum diaktifkan. Jangan menganggap seluruh seri ACR mempunyai peta yang sama.

[Manual APM](../../Acrel%20APM%20Modbus.pdf) menggunakan alamat **desimal**, tanpa dikurangi satu. Tabel halaman PDF 63 (cetak 60) menyebut energi primer pada **3000 sampai 3001 dalam Wh**, sedangkan contoh halaman 74 (cetak 71) menyebut **3050 sampai 3051**. Firmware mengikuti tabel pada 3000 (`0x0BB8`) dan tidak berganti alamat otomatis berdasarkan angka yang terlihat masuk akal. ABCD mengikuti contoh Float32 high-word-first pada manual. Ilustrasi konversi 52140 ke kWh pada halaman 74 juga tidak konsisten. Konversi mengikuti unit 1Wh pada tabel dan contoh eksplisit 589000Wh = 589kWh pada halaman yang sama. Wh dibagi 1000 menjadi kWh, dan varh dibagi 1000 menjadi kvarh.

APM800, APM801 dan APM810 memakai register primer pada tabel berikut. Semua nilai 32 bit mengikuti urutan ABCD, sedangkan nilai 16 bit memakai satu word. Kedua profil memakai total primer tanpa pengali CT/PT tambahan, meskipun trafo fisik tidak berasio 1:1.

<a id="production-read-descriptors"></a>

#### Descriptor pembacaan produksi

Skala pada tabel mengubah nilai register ke satuan keluaran. Data sekunder APM tetap tersedia sebagai pembanding diagnostik.

| Profil | Besaran | Alamat PDU | Word | Dekoder | Skala | Keluaran / basis | Halaman PDF |
| --- | --- | --- | --- | --- | --- | --- | ---: |
| ACR | Arus / probe kontak | `0x0064` | 1 | UInt16 | 0.01 | A, pengukuran manual | 14 |
| ACR | Tegangan | `0x0061` | 1 | UInt16 | 0.1 | V, pengukuran manual | 14 |
| ACR | Daya aktif | `0x0067` | 1 | Int16 | 0.001 | kW, bertanda | 14 |
| ACR | PF | `0x0073` | 1 | UInt16 | 0.01 | tanpa satuan | 15 |
| ACR | Frekuensi | `0x0077` | 1 | UInt16 | 0.01 | Hz | 15 |
| ACR | Energi impor | `0x0047` | 2 | Float32 | 1 | kandidat primer kWh | 15 |
| ACR | Energi reaktif | `0x004B` | 2 | Float32 | 1 | kandidat primer kvarh | 15 |
| APM | Arus | 1100 (`0x044C`) | 2 | Int32 | 0.001 | A, primer | 55 |
| APM | Tegangan | 1120 (`0x0460`) | 2 | Int32 | 0.1 | V, primer | 56 |
| APM | Daya aktif | 1156 (`0x0484`) | 2 | Float32 | 0.00001 | kW, primer (raw × 0.01 W / 1000) | 56 |
| APM | PF | 1183 (`0x049F`) | 1 | Int16 | 0.001 | tanpa satuan, peta primer | 57 |
| APM | Frekuensi / probe kontak | 252 (`0x00FC`) | 1 | Int16 | 0.01 | Hz, manual menyebut frekuensi nominal | 55 |
| APM | Energi impor | 3000 (`0x0BB8`) | 2 | Float32 | 0.001 | kWh, primer Wh / 1000 | 63 |
| APM | Energi reaktif induktif | 3004 (`0x0BBC`) | 2 | Float32 | 0.001 | kvarh, primer varh / 1000 | 63 |

PF, frekuensi, kWh aktif dan kvarh reaktif harus lolos sebagai satu snapshot. ID, FC03, panjang tepat serta CRC tetap diperiksa. Nilai harus finite, PF dalam −1,05…1,05, frekuensi dalam guard runtime bersama 40…70 Hz, dan energi nonnegatif tanpa sign bit Float32. Guard runtime bukan klaim rentang operasi vendor. Snapshot gagal tidak mengganti nilai sah sebelumnya dan tidak membuat checkpoint.

Katalog menampilkan fungsi, alamat, jumlah word, encoding, urutan ABCD, skala, satuan keluaran, basis, serta status validasi. `commissioningRequired` menyatakan kebijakan profil dan `profileReady` menunjukkan bahwa binding aktif memenuhi kebijakan. Descriptor yang bersumber dari manual tetap ditandai perlu pembandingan LCD setelah verifikasi unit tertentu.

<a id="commission-from-the-local-website"></a>

#### Aktivasi dari web lokal

1. Pilih model pada **Meter setup → Meter model**, cocokkan slave ID/baud/parity dan simpan. Untuk Rev.5, sambungkan GPIO42→DI, GPIO40←RO, serta GPIO41→DE dan /RE yang disatukan. Firmware tidak mengubah setting meter. Kedua manual mendokumentasikan baud hingga 38400.
2. Buka **Pencarian meter dan perangkat tersimpan**. Plan awal ACR adalah `0064:1,0047:2`, sedangkan APM `00FC:1,0BB8:2`. Editor plan memakai **heksadesimal**, termasuk alamat yang dikonversi dari manual APM. Jalankan scan terbatas sesuai setting yang diketahui.
3. Periksa dua respons terkonfirmasi dan kandidat Float32 ABCD/CDAB. Cocokkan energi aktif dan reaktif dengan halaman LCD yang sesuai melalui diagnostik di bawah. CRC sah belum membuktikan merek, unit atau urutan word. Bila ACR ternyata Wh/CDAB, atau APM hanya cocok pada 3050, jangan verifikasi profil ini.
4. Isi nama instalasi dan model/revisi, pilih binding profil, lalu catat hasil perbandingan raw/LCD pada catatan atau report. Centang verifikasi hanya jika alamat, urutan word, unit kWh/kvarh dan konversi cocok. Simpan, lalu pilih **Gunakan untuk pengukuran** pada record tersebut. Langkah ini dilakukan operator dari web tanpa mengganti firmware lagi.
5. Overview menampilkan status binding terverifikasi dan mulai menerima energi produksi. Binding tersimpan memakai record CRC yang sudah ada. Mengedit setting koneksi langsung melepas binding, sehingga pilih kembali record yang sudah diverifikasi. Sebelum verifikasi, counter utama dan checkpoint tidak menerima energi kandidat.

Plan universal lama tetap dibatasi delapan probe agar layout bukti persisten tidak berubah. Signature semua profil tidak muat sekaligus, sehingga profil baru memakai plan khusus di atas. Plan FC03 masih dapat diedit. Finding yang belum cocok tetap disimpan sebagai observasi.

<a id="read-only-diagnostic-comparisons"></a>

#### Pembandingan diagnostik hanya baca

Ketik setiap baris pada **web Command input + Run command** setelah masuk diagnostik. Pada INO mandiri, gunakan **Arduino IDE Serial Monitor INPUT, 115200 baud, Newline, lalu Enter/Send** per baris. Perintah ini bukan untuk terminal komputer. Nilai percobaan hanya RAM dan tidak memberikan otorisasi pencatatan produksi.

```text
profile acrel-acr
id 1
baud 9600
parity N
read
reg 0047 2
reg 004B 2
report
resume
```

Untuk APM, ketik `profile acrel-apm` pada input yang sama, samakan link aktual, lalu `read`. Bandingkan `reg 0BB8 2` (desimal 3000) dan `reg 0BEA 2` (desimal 3050, PDU `0x0BEA`) secara eksplisit bila menyelidiki perbedaan manual. `order normal`, `order swap` serta `scale` hanya mengubah percobaan diagnostik. Salin **OUTPUT** yang dihasilkan ke support bila perlu analisis, bukan mengetik label output sebagai perintah.

| Profil | Parameter | Alamat awal | Word / tipe | Satuan atau status | Halaman PDF |
| --- | --- | --- | --- | --- | ---: |
| ACR | Energi ekspor | `0x0049` | 2 / Float32 | primer, satuan dan urutan perlu verifikasi | 15 |
| ACR | Energi kapasitif | `0x004D` | 2 / Float32 | primer, satuan dan urutan perlu verifikasi | 15 |
| ACR | Daya reaktif | `0x006B` | 1 / Int16 | × 0.001 kvar | 15 |
| ACR | Daya semu | `0x006F` | 1 / UInt16 | × 0.001 kVA | 15 |
| APM | Energi ekspor primer | 3002 (`0x0BBA`) | 2 / Float32 | Wh × 0.001 ke kWh | 63 |
| APM | Energi kapasitif primer | 3006 (`0x0BBE`) | 2 / Float32 | varh × 0.001 ke kvarh | 63 |
| APM | Daya reaktif primer | 1164 (`0x048C`) | 2 / Float32 | × 0.01 var / 1000 ke kvar | 56 |
| APM | Tegangan/arus sekunder | 243 / 249 (`0x00F3` / `0x00F9`) | 1 / Int16 | × 0.1 V / × 0.001 A | 54 sampai 55 |
| APM | PF sekunder | 280 (`0x0118`) | 1 / Int16 | × 0.001 | 55 |
| APM | Daya aktif sekunder | 259 (`0x0103`) | 2 / Int32 | × 0.01 W | 55 |
| APM | Daya reaktif sekunder | 267 (`0x010B`) | 2 / Int32 | × 0.01 var | 55 |
| APM | Energi impor/ekspor sekunder | 300 / 302 (`0x012C` / `0x012E`) | 2 / Int32 | Wh, tidak digunakan untuk energi akhir | 55 |
| APM | Energi reaktif masuk/keluar sekunder | 304 / 306 (`0x0130` / `0x0132`) | 2 / Int32 | tabel mencetak 1WH, satuan reaktif perlu verifikasi | 55 |

Manual ACR mencetak “1 Word = 8 Byte” di dekat penjelasan Float32 dua word. FC03 memakai word 16 bit, sehingga lebar register pada tabel mengikuti layout Modbus.

<a id="storage-and-acceptance-limits"></a>

#### Validasi dan penyimpanan

Schema checkpoint 3 tetap 446 byte. Slot raw 32-bit menyimpan bit IEEE754 untuk profil Float32, dengan ID profil menentukan dekode ke nilai double kWh. Profil integer mempertahankan perhitungan lama. Record Float32 yang non-finite, negatif atau tidak konsisten ditolak meskipun CRC sah. Pembaca schema 1/2, bank registry serta jadwal sepuluh checkpoint tidak berubah. Pemeriksaan lonjakan memakai selisih energi hasil dekode dan resolusi Float32, bukan selisih bit sebagai jumlah kWh.

Hanya kWh aktif yang disimpan sebagai checkpoint, sedangkan kvarh tersedia langsung. Pengujian software tidak menggantikan pembandingan LCD pada instalasi asli. Integrasi ini tidak mengubah Wi-Fi, LoRa, partisi flash, library Modbus maupun scheduling RTC.

Perintah `primary` juga membaca pasangan energi primer terpilih dan mencetak kedua kandidat urutan word Float32. Nilai Float32 raw APM dalam Wh, sedangkan `read` menerapkan konversi profil menjadi kWh.

Gunakan sedikitnya dua pembacaan nonnol yang berubah mengikuti konsumsi. Counter nol atau pasangan word yang tidak berubah/simetris belum membuktikan urutan word maupun konversi unit.

<a id="habuer"></a>

### Habuer

Pilih **Habuer** jika meter yang terpasang cocok dengan rencana pembacaan di bawah. Bandingkan hasil dengan tampilan meter sebelum mencatat. Profil ini mengirim empat request FC03 secara terpisah melalui ModbusMaster. Bukti lapangan berasal dari sketch ESP32-S3 yang berhasil dipakai oleh pemilik proyek. Model persis dan manual pabrikan belum tersedia. SHA-256 sketch yang disimpan adalah `6ad372465827f8636a0dd2644bd205f86be4e954c68fb18da6454d642ee1447b`. [Sketch referensi asli](../references/habuer-field-reference.ino.txt)

<a id="read-plan-and-conversion"></a>

#### Urutan pembacaan dan konversi

| Urutan | Parameter | Alamat awal FC03 | Word | Decoder | Unit |
| --- | --- | --- | --- | --- | --- |
| 1 | Faktor daya | `0x0030` | 2 | IEEE754 Float32 ABCD | cos φ |
| 2 | Frekuensi | `0x0032` | 2 | IEEE754 Float32 ABCD | Hz |
| 3 | Energi aktif total | `0x0034` | 2 | UInt32 ABCD × 0,1 | kWh |
| 4 | Energi reaktif total | `0x0035` | 2 | UInt32 ABCD × 0,1 | kvarh |

Word pertama berisi 16 bit paling tinggi. Contohnya `0001 E240` berarti raw 123456 atau 12345,6 kWh. Angka ini merupakan total kumulatif yang dilaporkan meter, sehingga firmware tidak menambahkan pengali CT/PT. Rasio identitas pada metadata checkpoint menjelaskan konversi firmware, bukan menyatakan bahwa trafo fisiknya memiliki rasio 1:1.

Alamat awal `0x0034` dan `0x0035` yang terlihat bertumpang tindih dipertahankan sesuai transaksi referensi. Pembaca tidak menggabungkannya menjadi satu blok register dan tidak menebak alamat berikutnya dari lebar parameter sebelumnya. Belum ada alamat terverifikasi untuk arus, tegangan atau daya aktif sesaat, sehingga firmware tidak membaca register tersebut dan UI tidak menyajikannya sebagai hasil pengukuran.

Snapshot baru memerlukan empat respons dengan ID, fungsi, jumlah word, panjang dan CRC yang sah. PF harus finite dalam −1,05 sampai 1,05, sedangkan frekuensi harus finite dalam 40 sampai 70 Hz, sama dengan sketch referensi. Jika satu parameter gagal, seluruh kandidat ditolak. Nilai yang hilang tidak diganti nol dan nilai baru tidak dicampur dengan PF/frekuensi lama. Snapshot terakhir yang diterima tetap dapat dikenali dari umurnya.

Descriptor profil menentukan parameter wajib melalui bit mask. Status `readingQuality` menyediakan `required`, `transportFailed`, `invalid` dan `complete`, dengan bit PF=1, frekuensi=2, energi aktif=4 serta reaktif=8. Transaksi UART terakhir yang berhasil belum berarti seluruh snapshot lengkap jika parameter sebelumnya gagal.

<a id="select-habuer-from-the-website"></a>

#### Pemakaian melalui website

1. Buka **Pengaturan meter → Model meter**, pilih **Habuer**, sesuaikan setting serial yang terpasang dan pilih **Manual direction**, lalu simpan. Referensi memakai ID 1, baud 9600 dan 8N1. Pergantian model mempertahankan pilihan serial operator dan tidak mengubah setting meter secara otomatis.
2. Pada **Ringkasan**, counter utama menampilkan kWh aktif yang diterima. Parameter tambahan menampilkan PF, frekuensi dan energi reaktif. Status konversi menunjukkan **Total dari meter**. Jadwal akuisisi langsung tetap sekitar dua detik, bukan loop cetak 15 detik dari referensi.
3. Scanner produksi memakai `0x0030` dengan dua word sebagai probe awal. Respons terkonfirmasi menunjukkan komunikasi protokol, sedangkan akuisisi normal tetap harus meluluskan seluruh snapshot. Matriks pencarian dibatasi sampai 38400 sebagai kebijakan pencarian. Hanya 9600/8N1 yang dibuktikan oleh referensi, dan kandidat lain tidak dianggap spesifikasi vendor.
4. **Pencarian meter dan perangkat tersimpan** mencakup probe serta energi Habuer pada rencana default yang dihasilkan dari katalog. Temuan dapat diberi nama dan diikat ke Habuer setelah unitnya diperiksa. Bukti alamat register tidak otomatis mengidentifikasi merek, dan setelah aktivasi firmware tetap menjalankan validasi empat pembacaan.

<a id="diagnose-without-changing-production-settings"></a>

#### Perintah diagnostik

Masuk diagnostik pada **Pengaturan meter → Diagnostik UART**, lalu ketik setiap baris berikut di **Command input web dan tekan Run command**. Jika memakai sketch mandiri, ketik pada **INPUT Arduino IDE Serial Monitor, baud 115200, line ending Newline**, lalu tekan **Enter/Send** setelah setiap baris. Ini bukan perintah terminal komputer atau pesan yang langsung dikirim ke chat bantuan.

```text
profile habuer
id 1
baud 9600
parity N
direction manual
read
report
```

`read` memeriksa snapshot lengkap. `deeper` menampilkan empat query raw terpisah dan hasil konversinya. Gunakan `reg 0030 2`, `reg 0032 2`, `reg 0034 2` atau `reg 0035 2` pada input yang sama untuk memeriksa satu parameter. Setting percobaan hanya berada di RAM. Pilih **Lanjutkan pengukuran** atau ketik `resume` untuk memulihkan konfigurasi produksi tersimpan. Salin **OUTPUT** hasilnya ke chat bantuan hanya saat membagikan bukti.

<a id="checkpoints-and-wiring"></a>

#### Checkpoint dan wiring


<p align="center"><img src="../assets/wiring-habuer.svg" alt="Wiring Rev.5 dengan RS485 manual dan label A serta B pada meter Habuer." width="920"></p>
<p align="center"><sub><b>Gambar 2.3</b> Stasiun Rev.5 disambungkan ke Habuer sesuai label A dan B yang tercetak pada meter.</sub></p>


Sepuluh checkpoint kWh aktif tetap mengikuti jadwal WIB dengan DS3231 yang menyimpan UTC. Timestamp mengapit request dan respons energi yang sebenarnya, walaupun PF serta frekuensi dibaca lebih dahulu. Jendela penerimaan lima detik dan batas durasi siklus tetap berlaku. Snapshot yang ditolak tidak membentuk checkpoint atau menggeser baseline kontinuitas energi. ID dan konversi historis Fort/Acrel dipertahankan, sedangkan Habuer mendapat ID profil tetap 2. Energi reaktif masih berupa telemetri langsung dan belum menjadi seri checkpoint tersimpan tersendiri.

Sambungkan GPIO42 ke DI, GPIO40 dari RO dan GPIO41 ke DE serta /RE yang disatukan. Adapter arah bersama memberi settling 100 µs sebelum TX dan setelah kembali ke RX. Gunakan label A/B pada meter yang terpasang. Nomor terminal Habuer tidak diberikan, sehingga diagram tidak meminjam nomor terminal Fort atau Acrel. Posisi port pada gambar bersifat logis, bukan foto posisi pin fisik.

Tes native mengeksekusi ModbusMaster asli untuk urutan empat request, respons hilang, float invalid, penolakan kandidat parsial, konversi langsung serta round trip checkpoint dan registry. Tes browser memakai byte gzip yang dikirim firmware. Sketch yang dilaporkan berhasil menjadi bukti peta referensi, sementara firmware terpadu ini tetap memerlukan perbandingan LCD serta pemeriksaan timing pada perangkat sebenarnya.

API langsung menyediakan `meterEnergy` serta `meterAge` sebagai field nilai register yang umum. Nama `secondaryEnergy` dan `secondaryAge` lama dipertahankan sebagai alias kompatibilitas. Gunakan `meter.energyBasis` untuk membedakan total langsung meter dari counter sekunder yang memerlukan konversi trafo.

[Netlist sinyal Habuer](../wiring-habuer.csv)

<a id="schneider-pm5100"></a>

### Schneider PM5100

Pilih **Schneider PM5110 (D+R kWh)** untuk pencatatan baru. Profil membaca energi aktif Delivered + Received dalam kWh langsung dari register 2704. Cocokkan setelan serial dengan menu meter. Profil Delivered-only lama tetap dibaca dari arsip. [Wiring Rev.5](MANUAL.md#rev-5-wiring)

<a id="physical-meter-evidence"></a>

#### Bukti pengujian meter fisik

ESP32-S3 berhasil berkomunikasi dengan **Schneider Electric PM5110** (Product ID 15270 / `0x3BA6`) melalui Modbus RTU **FC03**, Slave ID **1**, **19200 baud**, **8E1**. Pada DevKit sebelumnya, wiring memakai TX GPIO17, RX GPIO18, DE dan /RE digabung pada GPIO16.

**Nilai kWh utama untuk pencatatan adalah D+R (Delivered + Received), bukan Delivered-only (D) dan bukan energi reaktif (kvarh).**

| Sumber | Register Schneider | Alamat PDU | Format | Hasil validasi |
| --- | ---: | --- | --- | ---: |
| **Energi aktif D+R, kWh utama** | **2704** | **2703 / `0x0A8F`** | **Float32 ABCD ×2 register** | **412.691,00000 kWh** |
| Energi aktif D, historis | 2700 | 2699 / `0x0A8B` | Float32 ABCD ×2 register | 411.196,75000 kWh |

Frame D+R yang terbukti CRC OK: TX `01 03 0A 8F 00 02 F6 38`, RX `01 03 04 48 C9 82 60 5D 25`. Payload `48 C9 82 60` menjadi **412691.0 kWh**. Selisih 1494,25 kWh dengan counter Delivered-only **tidak boleh** dianggap sebagai pemakaian dalam satu interval.

Karena penomoran register pada Excel dimulai dari satu, kurangi satu untuk memperoleh alamat Modbus PDU. Nilai energi sudah dalam **kWh**, bukan MWh atau Wh. CT/PT meter tidak boleh dikalikan lagi. Pada sekitar 412 ribu kWh, resolusi Float32 adalah 0,03125 kWh per langkah.

Payload Delivered-only `48 C8 C7 98` berarti **411196.75 kWh**. Sumber metadata adalah workbook `PM51xx_PM53xx_PMC Register List_v2011_v2021_R01.xls`.

<a id="immutable-profile-ids-and-archives"></a>

#### ID profil tetap dan keamanan histori

| ID | Key | Fungsi |
| --- | --- | --- |
| 6 | `schneider-pm5100` | Histori **Delivered-only** yang harus tetap dapat dibaca, tetapi tidak boleh dipilih untuk pencatatan baru |
| **7** | **`schneider-pm5100-dr`** | **Pencatatan PM5110 baru menggunakan D+R** |

Saat konfigurasi tersimpan dengan ID 6 dibuka oleh firmware baru, reader aktif otomatis diarahkan ke ID 7 dan ikatan perangkat lama dilepas. Nilai arsip ID 6 tidak diubah. Perbedaan ID memutus kontinuitas sehingga delta harian tidak mencampur D dan D+R. Konfigurasi NVS lama tidak ditimpa sampai pengaturan meter disimpan lagi secara normal.

Checkpoint tetap menyimpan payload Float32 32-bit dalam format arsip yang sama. Counter pembanding 64-bit pada register 3212 memiliki satuan Wh, **bukan** sumber utama yang dipotong menjadi 32-bit.

<a id="measurement-and-diagnostic-map"></a>

#### Peta pengukuran dan diagnostik

| Besaran | Register workbook | PDU desimal / hex | Encoding | Satuan |
| --- | ---: | --- | --- | --- |
| Energi aktif D+R (wajib) | 2704 | 2703 / `0x0A8F` | Float32 ABCD, 2 word | kWh |
| Energi aktif D (historis) | 2700 | 2699 / `0x0A8B` | Float32 ABCD, 2 word | kWh |
| Arus A (opsional) | 3000 | 2999 / `0x0BB7` | Float32 ABCD, 2 word | A |
| Tegangan A ke netral (opsional) | 3028 | 3027 / `0x0BD3` | Float32 ABCD, 2 word | V |
| Daya aktif total (opsional) | 3060 | 3059 / `0x0BF3` | Float32 ABCD, 2 word | kW |
| Faktor daya total (opsional) | 3084 | 3083 / `0x0C0B` | 4Q Float32, 2 word | cos φ |
| Frekuensi (opsional) | 3110 | 3109 / `0x0C25` | Float32 ABCD, 2 word | Hz |
| Energi reaktif Delivered (opsional) | 2708 | 2707 / `0x0A93` | Float32 ABCD, 2 word | kvarh |

Scanner LCD memakai arus rata-rata di register 3010 dan tegangan L-L rata-rata di 3026, sedangkan descriptor produksi memakai arus fase A di 3000 dan tegangan A-N di 3028. Keduanya tidak boleh dibandingkan langsung. Decoder power factor tetap mengikuti encoding empat kuadran dari worksheet *Data Types*.

Untuk raw finite di atas 1, gunakan `2 - raw`. Untuk raw di bawah −1, gunakan `-2 - raw`. Dekoder menolak non-finite dan nilai absolut di atas 2. API menampilkan cos φ hasil dekode tanpa flag lead/lag tersendiri. Register opsional tidak menjadi syarat pembacaan kWh.

[Ekstrak register workbook](../references/pm5100-registers.json).

<a id="restoring-the-known-good-acquisition-path"></a>

#### Pemulihan jalur akuisisi yang teruji

Scanner mandiri ESP32-S3 mengonfirmasi **ID 1, 19200 8E1**, arah manual GPIO16 dan FC03 PDU **0x0A8F** ×2 pada 9 November 2026. Data `48C9 EE18` berarti **413552.750 kWh** D+R. Counter Int64 Wh terpisah pada PDU 3211 menghasilkan **413552.798 kWh**. Pembacaan dilakukan berurutan. Kuantisasi Float32 dan pemakaian energi di antara pembacaan dapat menjelaskan selisih kecil.

Firmware memakai pembaca FC03 raw yang terbatas dengan pemeriksaan ketat ID, fungsi, jumlah byte, panjang, dan CRC. Uji native mereplay frame D+R, memeriksa dekode, serta menolak CRC rusak, ID salah, dan echo TX. Uji native tidak membuktikan timing UART pada perangkat fisik.

Platform `55.03.311` memerlukan pioarduino Core **6.1.19**. Jika terminal upload Windows menampilkan `6.2.0 is running`, pilih direktori terpisah dengan `PLATFORMIO_CORE_DIR`. Jalankan `python tools/setup-core.py` dari terminal komputer di root repositori dan arahkan VS Code ke Core tersebut sebelum mengulang upload. Skrip mempertahankan Core lain yang sudah terpasang. Pengaturan Core tidak memerlukan perubahan pada NVS, rasio CT/PT, atau wiring meter.

<a id="commissioning-and-website-integration"></a>

#### Commissioning dan integrasi website

Pada dashboard ESP32, buka **Meter setup**, pilih **Schneider PM5110 (D+R kWh)**, isi ID **1**, baud **19200**, parity **Even**, arah **Manual GPIO41**, lalu simpan.

Di **Meter setup → Diagnostic console**, masukkan baris berikut **satu per satu** pada kolom **Command input**, tekan **Run command** setiap kali. Alternatifnya gunakan **Arduino IDE Serial Monitor INPUT** dengan baud **115200**, line ending **Newline**, lalu Enter/Send.

```text
profile schneider-pm5100-dr
id 1
baud 19200
parity E
status
intermediate
read
deeper
```

Perintah `read` seharusnya menghasilkan kWh **D+R**, bukan Delivered-only. Angka 412691.0 kWh adalah pembacaan saat pengujian, bukan nilai konstan. Lakukan *Resume measurement* setelah diagnostik aktif selesai.

Pengiriman website memakai key **`schneider-pm5100-dr`** dan identitas profil internal 7. Apabila website atau registrasi perangkat masih mengunci key `schneider-pm5100`, perbarui integrasi secara eksplisit agar D+R diberi label yang sesuai. Gateway LoRa yang memvalidasi ID juga perlu mengenali ID 7.

Uji hardware membuktikan CRC dan decoding counter. Firmware terpasang, gateway, dan website masih memerlukan uji end-to-end sebelum dinyatakan siap produksi.

<a id="gas-flow-meter-register-map"></a>

## Peta register flow meter gas


<p align="center"><img src="../assets/gas-hourly-archive.svg" alt="Awal jam, jendela penerimaan lima detik, dan arsip gas 62 hari." width="920"></p>
<p align="center"><sub><b>Gambar 3.1</b> Pembacaan yang diterima tepat waktu pada awal jam masuk ke arsip LittleFS khusus yang diperiksa dengan CRC dan disimpan selama 62 hari.</sub></p>


Peta register diidentifikasi dari tangkapan respons di lapangan dan dibandingkan dengan tampilan meter. Transport FC03 bersama membaca 12 word dari alamat PDU 0. Panjang, fungsi, slave, dan CRC diperiksa sebelum mendekode nilai Float32 CDAB. [Kontrak data lapangan](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/docs/DATA_CONTRACT.md) · [Fixture tangkapan respons](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/tests/field_frames.hpp)

| PDU berbasis nol | Field | Satuan |
| --- | --- | --- |
| 0 | Suhu | °C |
| 2 | Tekanan | kPa |
| 4 | Debit aktual | m³/h |
| 6 | Debit standar | Nm³/h |
| 8 dan 10 | Komponen high dan low total | Direkonstruksi menjadi Nm³ |

Kondisi standar ialah 293,15 K (20 °C) dan 101,325 kPa. Total dihitung sebagai `double(high) × 100 + double(low)`. Decoder menolak komponen total non-finite, high pecahan atau di luar batas, dan low di luar [0, 100). Frame dengan total valid tetap menyediakan total jika pembacaan lain tidak tersedia. Nilai non-finite dan nilai tekanan atau debit negatif dibiarkan kosong di dashboard, tidak dihitung untuk alarm ambang, dan tidak dikirim melalui HTTPS. Suhu negatif yang finite tetap diterima. Timeout respons adalah 450 ms. Setelah tiga kegagalan, jeda antarpercobaan menjadi sekurang-kurangnya lima detik. Sampel kedaluwarsa pada umur 3,5 detik.

Setiap kolom memakai dua word dalam satu request FC03. Komponen high harus berupa bilangan bulat dalam [0, 10.000.000]. Kunci profil adalah `gas-turbine` dan pengenal trace/profil bernilai 254. Suhu dapat bernilai negatif. Kondisi standar berlaku pada volume yang dinormalisasi meter. Atur interpretasi tekanan serta, untuk LPG, densitas dan kompresibilitas pada menu meter.

<a id="gas-mode-settings-record"></a>

### Record pengaturan mode gas

Bank pengaturan tersendiri memulai mode Power sampai operator menyimpan mode lain. Core 1 menerapkan hasil simpan yang terverifikasi pada batas transaksi UART dan menghapus status pengukuran langsung dari mode sebelumnya. Bank yang tidak dapat dipulihkan membutuhkan penyimpanan eksplisit sebelum akuisisi diteruskan. Versi 1 mempertahankan mode dan skala gauge serta memakai nilai default untuk kolom tambahan versi 2. Hanya reader terpilih yang memakai UART1.

| Pengaturan | Nilai awal | Nilai yang diterima |
| --- | --- | --- |
| ID slave Modbus | 1 | 1 sampai 247 |
| Baud | 9600 | 1200, 2400, 4800, atau 9600 dengan 8N1 |
| Interval polling | 1.000 ms | 1.000 sampai 60.000 ms |
| Skala penuh gauge | 50 Nm³/h | 1 sampai 10.000.000 Nm³/h |
| Rollover totalizer | 100.000.000 Nm³ | 1 sampai 1.000.000.000 Nm³ |

Mask alarm memakai bit 0 sampai 3 untuk `pressure_low`, `pressure_high`, `flow_high`, dan `link_lost`. Default mask bernilai nol. Aktivasi atau pemulihan ambang secara default memerlukan tiga sampel berturut-turut (rentang 1 sampai 30). Default kehilangan link adalah 10.000 ms dengan rentang 3.500 sampai 3.600.000 ms. Pemulihan memerlukan jumlah sampel segar sesuai setelan. Ambang default tekanan adalah 0 dan 50.000 kPa, sedangkan ambang default aliran adalah 50 Nm³/h. Batas tekanan adalah 50.000 kPa dan batas aliran adalah 10.000.000 Nm³/h. Histeresis default nol dan harus tidak negatif serta finite. Batas histeresis alarm tekanan rendah adalah 50.000 dikurangi nilai ambangnya. Untuk kedua alarm tinggi, batas histeresis sama dengan nilai ambangnya.

Payload v2 berukuran 49 byte dibungkus dalam envelope CRC bernomor generasi yang diverifikasi pada `source2_a` dan `source2_b`. Bank v1 berukuran enam byte (`source_a`, `source_b`) memuat versi, mode, dan skala gauge pada offset 0, 1, dan 2. Bank ini hanya dibaca jika belum ada bank v2. Kolom numerik memakai little-endian. POST `/api/meter-source` membutuhkan otorisasi dan mengantrekan penyimpanan. HTTP 202 mengonfirmasi penerimaan antrean dan hasil perintah mengonfirmasi simpan terverifikasi. `/api/status` melaporkan `meterSource.flow` bersama `meterSource` dan `gas.sample`. Mode Flow menambahkan `gas.alarms`, `gas.archiveReady`, serta `gas.hourly`, yang berisi waktu akhir UTC dan 48 nilai konsumsi berurutan dalam Nm³ dengan null untuk data yang kosong.

| Offset | Tipe | Kolom |
| --- | --- | --- |
| 0 | u8 | Versi 2 |
| 1 | u8 | Mode (0 Power, 1 Flow) |
| 2 | u32 | Skala penuh gauge |
| 6 | u8 | Modbus slave ID |
| 7 | u32 | Baud |
| 11 | u32 | Interval polling (ms) |
| 15 | u32 | Rollover modulus (Nm³) |
| 19 | u8 | Mask pengaktifan alarm |
| 20 | u8 | Debounce |
| 21 | u32 | Timeout kehilangan link (ms) |
| 25, 29 | f32, f32 | Ambang tekanan rendah dan histeresis |
| 33, 37 | f32, f32 | Ambang tekanan tinggi dan histeresis |
| 41, 45 | f32, f32 | Ambang aliran standar tinggi dan histeresis |

[Dekoder](../../firmware/include/flow_meter.h) · [Codec pengaturan](../../firmware/include/flow_settings.h)

<a id="record-formats"></a>

## Format rekaman


<p align="center"><img src="../assets/storage-pipeline.svg" alt="Alur penyimpanan dari core 1 melalui NVS dan LittleFS serta slot pemulihan." width="920"></p>
<p align="center"><sub><b>Gambar 4.1</b> Core 1 menulis checkpoint ber-CRC melalui NVS dan LittleFS yang diverifikasi serta mempertahankan data pemulihan saat perangkat dimulai ulang.</sub></p>


Hari listrik berukuran 446 byte (schema 3) atau 426 byte (schema 1 dan 2). Hari gas berukuran 778 byte dan berisi 24 baris per jam UTC. Semua kolom multibyte memakai little-endian. Offset baris dihitung dari awal baris. CRC memakai polinomial `0xA001` dan nilai awal `0xFFFF`. Arsip listrik dan gas terpisah. [Codec listrik](../../firmware/include/checkpoint_log.h) · [Codec gas per jam](../../firmware/include/flow_hourly.h)

| Record | Offset dan tipe | Ukuran |
| --- | --- | ---: |
| `CPT1` | 0 magic ASCII, 4 u16 schema, 6 u16 jumlah = 10, 8 u32 hari WIB, 12 u32 revisi, 16 u32 generasi, 20 u32 penanda jadwal `0x06001900` | 24 |
| Baris listrik | 0 u8 status, 1 u8 slave, 2 parity ASCII, 3 u8 arah, 4 u32 UTC awal, 8 u32 UTC capture, 12 u32 bit counter mentah, 16 u32 baud, 20 u16 pembilang PT, 22 u16 penyebut PT, 24 u16 CT, 26 f64 kWh, 34 u32 generasi, 38 u8 profil, 39 nol, 40 u16 ID meter tersimpan (khusus schema 3) | 42 / 40 |
| `GHR1` | 0 magic ASCII, 4 u32 hari UTC | 8 |
| Baris gas | 0 u32 UTC awal, 4 u32 UTC capture, 8 f64 total Nm³, 16 f32 suhu °C, 20 f32 tekanan kPa, 24 f32 aktual m³/h, 28 f32 standar Nm³/h | 32 |
| Trailer kedua format | u16 CRC Modbus atas seluruh byte sebelumnya | 2 |
| Header file tren `GTR1` | 0 magic ASCII, 4 u32 hari UTC, 8 u32 sidik binding, 12 u16 nol, 14 u16 CRC atas byte 0 sampai 13 | 16 |
| Record tren | 0 u8 jenis (`C` capture, `A` diterima, `R` ditolak), 1 u8 selisih capture dalam detik, 2 u32 slot UTC, 6 f64 total Nm³, 14 f32 suhu °C, 18 f32 tekanan kPa, 22 f32 aktual m³/h, 26 f32 standar Nm³/h, 30 u16 CRC atas byte 0 sampai 29 | 32 |

Sepuluh slot berada pada 06:00, 06:30, 07:00, 07:30, 08:00, 17:00, 17:30, 18:00, 18:30, dan 19:00 WIB (UTC+7). Status 0, 1, dan 2 berarti menunggu, tercatat, dan terlewat. Semua byte setelah status bernilai nol pada baris yang menunggu atau terlewat. Schema 1 mewajibkan byte 38 bernilai nol dan memakai Fort ID 0. Schema 2 membaca profil tersimpan tanpa ID meter tersimpan. Kedua skema historis memakai ID meter tersimpan nol. Generasi hari dan baris, pengaturan sumber, serta rasio harus lolos pemeriksaan codec. Bit mentah Float32 ditafsirkan menurut profil tetap. Hasil kWh finite dan nonnegatif harus cocok dengan nilai binary64 tersimpan dalam toleransi `16 × DBL_EPSILON × max(1, expected)`. Slot yang kosong tetap kosong. Selisih hanya dihitung untuk dua slot tercatat bertetangga pada shift, sumber, dan generasi kontinuitas yang sama tanpa penurunan counter mentah atau hasil dekode.

Kedua jenis record mewajibkan request dimulai pada atau setelah target. Capture paling lambat dua detik setelah request dan paling lambat target + 5 detik. Listrik juga membatasi durasi monotonik grup menjadi 2,5 detik. Dekoder gas menerima jam kosong hanya jika seluruh 32 byte bernilai nol. Jam terisi memerlukan total finite dan nonnegatif. Konsumsi per jam memakai dua total berurutan, dengan rollover hanya saat melewati batas atas 90% dan batas bawah 10%. Jam yang tertahan oleh staging flash tetap menunggu di RAM dan dicoba lagi meskipun mode beralih ke Power. Sumber waktu yang tidak tersedia dapat meninggalkan celah. LittleFS mempertahankan gas selama 62 hari dan listrik dalam rentang 31 hari termasuk hari aktif.

Tren gas lima menitan memakai ring simpan-lalu-kirim tersendiri ([penyimpanan tren](../../firmware/include/gas_trend_store.h)). Setiap hari UTC memiliki satu file yang hanya ditambah di akhir, `/gt<hari mod 14>.bin`, berukuran paling besar 16 + 600 × 32 = 19.216 byte: 288 capture, 288 record pelepasan, dan ruang untuk 24 record pengisi setelah listrik padam. Empat belas file menampung 4.032 slot. Record capture ditambahkan dan dibaca ulang begitu titik diambil, sedangkan record pelepasan baru menyusul setelah website menjawab. Record pelepasan menyimpan byte 1 serta byte 6 sampai 29 bernilai nol. Record yang gagal CRC diabaikan, record yang terpotong karena listrik padam diisi sampai batas record berikutnya pada penambahan berikutnya, header yang rusak memindahkan file ke `/gt.bad` (satu salinan disimpan). File yang dimulai dengan registrasi website sebelumnya dipakai seperti file lain: titik tanpa jawaban dikirim ke kartu yang sekarang, dan titik yang sudah dijawab tidak dikirim lagi. Capture pertama pada hari UTC baru menggantikan file pada posisi yang sama, yaitu hari 14 hari sebelumnya, dan menghitung record yang belum dikonfirmasi sebagai dibuang. Record yang lebih tua dari 14 hari tidak pernah dikirim ulang. Pengunggah membaca satu potongan 256 byte setiap kali dan hanya menyimpan titik terbaru di RAM.

Validasi sumber listrik mewajibkan slave 1 sampai 247, baud positif hingga 1.000.000, parity ASCII N/E/O, dan arah 0 atau 1. Rasio berada dalam 1 sampai 9999, dengan penyebut 1 kecuali rasio pecahan Fort dan rasio identitas untuk total langsung. Pembacaan listrik menjadi prioritas dua detik sebelum checkpoint. Selama jendela lima detik, retry yang memenuhi syarat menargetkan 250 ms dengan tetap mengikuti jeda transport. Request batas jam gas yang gagal dicoba lagi setelah 500 ms dalam jendela yang sama. Untuk melindungi penyimpanan cursor ACK gas, upload arsip dijeda sejak 15 detik sebelum hingga 20 detik sesudah pergantian jam. Penyimpanan flash mempertahankan salinan staging yang sah sebelum mengganti record utama. Hari listrik yang belum diarsipkan harus diamankan sebelum rollover. Jika kedua slot pemulihan terisi, rollover dijeda.

<a id="lora-wire-protocol"></a>

## Protokol wire LoRa


<p align="center"><img src="../assets/lora-link.svg" alt="Pertukaran HELLO, sampel, fragmen, ACK, dan poll antara stasiun dan gateway." width="920"></p>
<p align="center"><sub><b>Gambar 5.1</b> Frame beralamat dan konfirmasi terautentikasi mengoordinasikan stasiun dan gateway terpisah.</sub></p>


Gunakan kontrak biner ini di station Heltec S3 dan gateway ESP32-C3 yang terpisah. Energy Station v1 memakai raw LoRa dengan header eksplisit, IQ normal, CRC paket, dan kunci bersama 32 byte. Uraikan byte aplikasi mengikuti tabel di bawah. [Setelan radio](MANUAL.md#raw-lora-and-antenna) · [Catatan pengembangan gateway](#c3-gateway-handoff)

Radio v1 yang dapat diatur dimulai dalam keadaan nonaktif. Default adalah Network 1, Gateway 1, Node 2, 14 dBm, periode telemetri 60 detik, batas ACK 10 detik, dua retry, dan kunci 32 byte yang belum disetel. Validator menerima 863 sampai 928 MHz, 125/250/500 kHz, SF7 sampai SF12, CR4/5 hingga 4/8, preamble 8 sampai 64, 0 sampai 22 dBm, telemetri 30 sampai 3600 detik, batas ACK 1 sampai 60 detik, dan 0 sampai 4 retry. ID jaringan dapat bernilai 1 sampai 65535. Aktivasi memerlukan kunci bukan nol. Batas tersebut milik codec dan frekuensi, daya, serta airtime yang dipakai harus mengikuti persyaratan spektrum di lokasi.

<a id="representation-and-radio-defaults"></a>

### Representasi dan parameter default

Kedua sisi menyamakan carrier, bandwidth, SF, coding denominator, preamble dan sync byte. Default adalah 915 MHz, 125 kHz, SF7, CR4/5, preamble 8 dan sync 0x12. Pada RadioLib SX126x, sync logis 0x12 dipetakan ke register 0x1424. Integer aplikasi multibyte memakai little endian, terpisah dari urutan register Modbus. Jangan mengirim struct dengan padding native.

Paket berisi header 24 byte, payload 0 sampai 112 byte dan tag 16 byte, maksimum 152 byte. Tag adalah 16 byte pertama `HMAC-SHA256(key, header || payload)` dan diperiksa constant time sebelum frame ditafsirkan. CRC fisik LoRa berbeda dari CRC capture. Payload diautentikasi tetapi tidak dienkripsi.

| Offset | Byte | Arti |
| --- | --- | --- |
| 0 | 2 | ASCII `ES` |
| 2 | 1 | Versi protokol 1 |
| 3 | 1 | HELLO 1, ACK 2, TELEMETRY 3, POLL 4 atau CHECKPOINT 5 |
| 4 | 2 | Network ID bukan nol |
| 6 | 2 | ID sumber 1 sampai 65534 |
| 8 | 2 | ID tujuan 1 sampai 65534, berbeda dari sumber |
| 10 | 1 | Panjang payload tepat, maksimum 112 |
| 11 | 1 | Reserved, nol |
| 12 | 4 | Sequence bukan nol |
| 16 | 8 | Session nonce node bukan nol |
| 24 | variabel | Payload |
| 24 + panjang | 16 | Tag HMAC-SHA256 terpotong |

Versi, reserved bit, panjang, alamat, jaringan, session dan autentikasi yang salah ditolak. Node membuat nonce acak 64 bit saat boot, perubahan radio atau pairing ulang. Session bukan timestamp RTC. Sequence node naik dalam session yang sama dan session diganti sebelum wrap. Sequence POLL gateway meningkat dengan jarak maju signed 32 bit dan dimulai ulang pada session node baru.

<a id="hello-and-ack"></a>

### HELLO dan ACK

| Jenis | Offset payload | Byte | Kolom |
| --- | ---: | ---: | --- |
| HELLO | 0 | 1 | Schema checkpoint 3 |
| HELLO | 1 | 1 | Kapabilitas `0x07` (live, checkpoint, autentikasi) |
| HELLO | 2 | 22 | Versi firmware diakhiri NUL, padding nol |
| ACK | 0 | 1 | Jenis frame yang dikonfirmasi |

HELLO memiliki payload 24 byte. Byte 0 berisi schema checkpoint3, byte 1 capability bit 0 sampai 2 untuk live, retrieval checkpoint dan autentikasi, lalu byte 2 sampai 23 berisi versi firmware berakhiran nol dan padding nol. Gateway memeriksa HMAC serta ID sebelum menerima session.

ACK memiliki satu byte tipe yang diakui. ID sumber/tujuan ditukar, network/session dipertahankan dan sequence disalin dari paket yang diakui. ACK HELLO berisi 1, telemetry3 dan checkpoint5. ACK tidak cocok tidak menyelesaikan paket aktif. Status paired hanya muncul setelah HELLO node mendapat ACK terautentikasi yang benar.

Gateway beberapa node sebaiknya menyimpan key terpisah untuk setiap ID node. Gateway menghapus duplikasi berdasarkan `(network, node, session, sequence)` dan mengirim ulang ACK untuk duplikat valid tanpa menggandakan penyimpanan. Retry node mempertahankan byte dan sequence sama. Key tidak disiarkan atau dinegosiasikan melalui frame tanpa autentikasi.

<a id="telemetry"></a>

### TELEMETRY

Payload 32 byte membawa engineering kWh yang sudah dikonversi menurut profil meter. Gateway tidak mengalikan CT/PT kembali.

| Offset payload | Byte | Arti |
| --- | --- | --- |
| 0 | 4 | Sequence POLL terkait, atau 0 untuk periodik |
| 4 | 4 | UTC dari DS3231, 0 jika RTC bukan sumber waktu aktif |
| 8 | 4 | Usia sampel meter dalam milidetik |
| 12 | 1 | Flag validitas |
| 13 | 1 | ID profil meter immutable |
| 14 | 2 | ID inventori tersimpan, 0 jika belum terikat |
| 16 | 4 | Nomor hari WIB saat ini |
| 20 | 4 | Revision checkpoint |
| 24 | 8 | IEEE754 binary64 engineering kWh little endian |

Flag bit 0 berarti energi valid tersedia dan tidak lebih tua dari 15 detik, bit 1 referensi RTC DS3231 valid, bit 2 record checkpoint durable lokal, bit 3 kontak meter online dan bit 4 diagnostik/discovery/scan aktif. Saat bit 0 nol, kWh berarti tidak tersedia walaupun placeholder nol. Jangan mengubah data hilang menjadi pengukuran nol. Usia mencakup waktu tunggu worker. UTC berasal dari referensi owner dan bukan browser.

<a id="gateway-poll-and-checkpoint-fragments"></a>

### POLL dan fragmen checkpoint

| Offset POLL | Byte | Kolom |
| ---: | ---: | --- |
| 0 | 1 | Mode 0 untuk telemetri live atau 1 untuk hari checkpoint |
| 1 | 4 | Hari WIB little-endian, nol untuk hari aktif |

POLL memiliki lima byte. Byte 0 memilih 0 untuk live atau 1 untuk checkpoint, lalu byte 1 sampai 4 berisi nomor hari WIB. Hari 0 memilih hari capture saat ini. Poll diterima setelah pairing, sequence replay ditolak dan hanya satu query arsip dapat menunggu. Poll sibuk/ditolak tidak menyatakan pembacaan sukses. Gunakan sequence baru meningkat ketika respons kedaluwarsa. Versi 1 tidak menyediakan tulis register, set RTC, reboot atau konfigurasi radio lewat udara.

Poll live menghasilkan telemetry dengan sequence request pada byte 0 sampai 3. Poll arsip menghasilkan CHECKPOINT. Setiap fragmen memiliki sequence node baru dan membutuhkan ACK sendiri. Node dapat menyisipkan satu telemetry live yang jatuh tempo atau diminta di antara fragmen tanpa mengakhiri transfer arsip. Batas satu frame live sebelum fragmen berikutnya menjaga kedua aliran tetap maju ketika pacing lebih lama dari interval telemetry.

| Offset payload fragmen | Byte | Arti |
| --- | --- | --- |
| 0 | 4 | Sequence POLL terkait |
| 4 | 4 | Nomor hari WIB sebenarnya |
| 8 | 2 | Offset byte pada record |
| 10 | 2 | Ukuran total record 446 |
| 12 | 1 sampai 100 | Byte record berurutan |

Fragmen terakhir lebih pendek. Periksa batas, overlap, isi duplikat, session, sequence request dan hari. Satu transfer memakai snapshot beku. Record schema 3 mengikuti `checkpoint_log.h`, termasuk magic, ukuran, validasi semantik dan CRC16 polinomial Modbus little endian. Timestamp capture dan ID sumber tetap immutable. Schema1/2 lama dibaca node lalu diserialisasi ke schema 3 tanpa membuat ID inventori yang tidak ada.

Validasi record lengkap sebelum memasukkannya ke database. Gunakan hari, revision dan identitas capture/sumber untuk penyimpanan idempotent. ACK radio berarti penerimaan paket dan belum membuktikan commit database. Log lokal dipertahankan terlepas dari ACK, sehingga seluruh hari dapat diminta lagi setelah gateway crash. Hari yang tidak tersedia tidak menghasilkan fragmen dan menambah drop counter. Tampilkan unavailable, bukan nol atau record kosong yang sukses.

<a id="timing-and-limits"></a>

### Waktu dan batas

Satu paket node menunggu penyelesaian. Setelah TX, radio kembali RX kontinu dan menunggu ACK dengan default 10 detik. Dua retry berarti tiga percobaan total. Backoff acak dan pacing 1% per boot membatasi seluruh frame keluar. Telemetry yang belum pernah TX diperbarui sebelum percobaan pertama. Paket live lebih tua dari 15 detik dibuang agar tidak diulang sebagai nilai segar, sedangkan fragmen record tetap merupakan data bertanggal. Pada parameter lambat, anggaran ini dapat menunda retry lebih lama daripada timeout ACK. Gateway perlu menjadwalkan respons half duplex dan laju poll beberapa node sesuai kondisi itu.

Mulai 3.4.1, ACK yang cocok untuk frame yang sudah dikirim dan masih aktif juga diterima saat menunggu retry. Frame yang sudah dihentikan, session baru atau TX yang sedang aktif tidak menerima ACK tersebut. Jendela acak TX pertama minimal 5 detik untuk HELLO dan 1,5 detik untuk frame lain, mengikuti airtime hingga 30 detik sebelum offset kecil ID node. Deadline POLL perlu mencakup contention, duty dan layanan owner, bukan disamakan dengan timeout ACK node.

Setelah retry habis, sesi menjadi unpaired dan HELLO dicoba kemudian. ESP32 tidak direset dan log tidak dihapus. Telemetry mengambil sampel terbaru. Antrean arsip/kontrol terbatas. Core 1 membaca arsip di luar capture mendesak, sedangkan core 0 memiliki SPI/radio. Jangan menganggap node melayani arus request tanpa batas.

[Test vector publik](../lora-v1-vector.json) memuat body HELLO, key uji, tag dan paket lengkap. Key publik itu tidak boleh digunakan pada instalasi. Fixture membantu tes codec/HMAC gateway, bukan bukti RF. Firmware gateway, database durable, jangkauan dan pairing fisik tetap menjadi pekerjaan penerimaan terpisah.

Jendela contention awal adalah max(5000 ms, 8 × airtime) untuk HELLO atau max(1500 ms, 3 × airtime) untuk frame lain, dengan batas 30.000 ms sebelum offset `17 × (nodeId mod 23)` ms. Duty gate menunggu 100 × airtime sejak awal TX menggunakan durasi udara yang dibulatkan ke atas. Backoff CAD menambahkan airtime + 300 ms (1500 ms ketika airtime di atas 1200 ms) ke jeda acak di bawah min(12.000, 1.000 × 2^min(streak, 4)) ms. Heltec memakai DIO3 untuk TCXO dan DIO2 untuk switch RF, dengan settling reset 10 ms dan timeout BUSY 100 ms. Periksa modul gateway sebelum memakai pengaturan khusus board ini.

<a id="wire-v1-radio-settings-record"></a>

### Record pengaturan radio wire v1

Core 1 memverifikasi record pengaturan 80 byte setelah menulis bank NVS selang-seling (`lora_a`, `lora_b`). Generasi sah terbaru dipakai. Record ini terpisah dari frame radio. Nilai multibyte memakai little-endian.

| Offset | Kolom |
| --- | --- |
| 0 sampai 4 | ASCII `LRC1` lalu u8 schema 1 |
| 5 sampai 7 | Enable, SF, dan penyebut coding (tiga u8) |
| 8, 10, 12 | u16 bandwidth (kHz), u16 preamble, u32 carrier (Hz) |
| 16, 18, 20 | u16 ID node, gateway, dan jaringan |
| 22 sampai 25 | i8 dBm, u8 sync word, u8 retry, nol cadangan |
| 26, 30 | u32 periode telemetri dan ACK (ms) |
| 34 sampai 65 | Kunci node 32 byte |
| 66 sampai 77 | u32 generasi bukan nol, lalu delapan byte nol |
| 78 sampai 79 | u16 CRC16 atas byte 0 sampai 77 |

[Codec wire](../../firmware/include/lora_protocol.h) · [Service radio](../../firmware/src/lora_service.cpp) · [Netlist radio](../wiring-lora.csv)

<a id="lora-point-to-multipoint"></a>

## LoRa titik ke banyak titik


<p align="center"><img src="../assets/lora-ptmp.svg" alt="Tiga stasiun panel terhubung ke satu gateway dan server jaringan." width="920"></p>
<p align="center"><sub><b>Gambar 6.1</b> Tiga stasiun dengan alamat masing-masing berbagi satu gateway dan waktu radio half-duplex.</sub></p>


Hubungkan beberapa station Heltec ke satu gateway ESP32-C3 dalam topologi bintang. Setiap board memakai SX1262 sendiri. Samakan parameter radio di kedua sisi, lalu atur ID station dan kunci yang cocok agar gateway dapat mengirim ACK terautentikasi. [Kontrak biner Energy Station v1](#lora-wire-protocol)

Gateway umumnya mendengarkan kiriman periodik station, memeriksa frame dengan key milik station tersebut lalu membalas ACK beralamat. Gateway juga dapat meminta nilai live atau hari checkpoint dari satu station. Wi-Fi kantor dipakai gateway untuk meneruskan data ke backend melalui worker tersendiri. Station di ruang panel tetap membaca dan menyimpan meter tanpa jangkauan router atau kredensial Wi-Fi milik gateway.

<a id="what-the-identifiers-mean"></a>

### Arti setiap ID

| Pengaturan | Arti | Contoh |
| --- | --- | --- |
| ID jaringan | Identitas aplikasi dalam header radio. Samakan pada gateway dan semua station. Angka ini tidak memilih frekuensi dan tidak mencegah tabrakan RF. | `1` untuk instalasi ini |
| ID gateway | Alamat radio receiver tujuan. Semua station yang menuju receiver ini memakai angka yang sama. | `1` untuk receiver kantor |
| ID node | Alamat radio station ini, wajib unik dalam jaringan dan berbeda dari alamat gateway. | `2`, `3`, `4` untuk tiga panel |
| Slave ID Modbus | Alamat meter pada kabel RS485 lokal. Kabel yang terpisah boleh sama-sama menggunakan slave `1`. | `1` pada setiap bus panel terpisah |
| Saved meter ID | ID inventori lokal dalam checkpoint satu station, bukan alamat radio global. | Simpan bersama ID jaringan dan node |
| Profile ID | Identitas dekode immutable, misalnya Fort atau map total ADL400 yang terverifikasi. | Total ADL400 saat ini memakai profil `5` |
| Pairing key | Secret 32 byte untuk HMAC satu station. Gateway menyimpan key yang sesuai pada entri node tersebut. | Key hasil generate berbeda pada setiap station |

Node `2` dan gateway `1` merupakan dua endpoint dalam ruang alamat yang sama. Jaringan `1` juga dapat berisi node `3` dan `4`. Jangan menyalakan beberapa station dengan ID node bawaan `2` yang sama. SSID dan IP tidak menggantikan ID radio ini. Sync word membantu penerimaan PHY, tetapi bukan key autentikasi.

<a id="configure-a-three-station-installation"></a>

### Contoh pengaturan tiga station

1. Build firmware [gateway ESP32-C3](https://github.com/gedxxe/esp32-modbus-energy-gateway) dari folder `firmware/` menggunakan PlatformIO. [Brief pengembangan gateway](#c3-gateway-handoff) menyertakan kontrak implementasi. Tentukan ID gateway `1`, ID jaringan `1` dan PHY yang sama dengan node. Default carrier dapat diubah dari `915 MHz`, dengan bandwidth `125 kHz`, `SF7`, `CR4/5`, preamble `8`, sync logis `0x12`, explicit header, IQ normal dan CRC LoRa aktif. Sesuaikan instalasi dengan ketentuan spektrum pada [panduan radio](MANUAL.md#raw-lora-and-antenna).
2. Di S3 pertama, buka IP AP atau IP client lalu pilih **Perangkat & arsip → Node LoRa / SX1262**. Isi ID node `2`, ID gateway `1` dan ID jaringan `1`. Generate key baru, lalu salin ke entri node `2` pada inventori gateway sebelum menyimpan. Key tersimpan tidak dapat diambil kembali melalui HTTP.
3. Gunakan ID node `3` untuk panel kedua dan `4` untuk panel ketiga. Gateway, jaringan dan PHY tetap sama, sedangkan setiap station memakai key sendiri. Pengaturan Modbus mengikuti meter yang terpasang pada masing-masing panel.
4. Uji satu station dahulu. Setelah inisialisasi SX1262 berhasil, HELLO harus mendapat ACK yang alamat, session dan autentikasinya cocok. Periksa counter RX/ACK serta RSSI/SNR terakhir. ID gateway tersimpan atau SPI berhasil belum membuktikan pertukaran RF.
5. Tambahkan station lain satu per satu. Gateway perlu memiliki baris tersendiri untuk setiap `(jaringan, node)`, lengkap dengan nama, session, nilai terakhir, waktu terima, usia sampel dan error. Pastikan paket node `3` tidak mengubah nilai node `2`.
6. Minta satu hari tersimpan dari satu station. Gateway merakit lima fragmen ber-ACK menjadi record beku 446 byte, memeriksa CRC/semantik lalu menyimpannya tanpa duplikasi. Hari yang tidak tersedia tetap unavailable. Cocokkan dengan ekspor checkpoint lokal station tersebut.
7. Uji Wi-Fi kantor terputus, gateway restart dan satu station dimatikan secara terpisah. Pembacaan lokal harus tetap berjalan. Periksa pemulihan backlog receiver dan session baru setelah restart node sebelum menerima instalasi sebagai selesai diuji.

<a id="shared-radio-time-and-capacity"></a>

### Pembagian waktu radio

Satu SX1262 memakai satu konfigurasi penerimaan dan tidak dapat menerima station lain saat sedang TX. Link v1 memakai alamat tujuan, random contention terbatas dan retry. Belum ada negosiasi slot TDMA, reservasi bebas tabrakan, mesh atau concentrator multichannel. Polling gateway mengurutkan pekerjaan yang diminta tetapi tidak membungkam uplink periodik node.

Mulai 3.4.1, HELLO pertama memakai jendela acak minimal lima detik, meningkat mengikuti airtime sampai 30 detik. TX pertama lainnya memiliki jendela mengikuti airtime dengan minimum 1,5 detik. ACK yang cocok untuk frame yang sudah pernah dikirim masih diterima saat menunggu retry. ACK ditolak setelah frame dihentikan atau session berubah. Byte retry tetap sama dan nilai live kedaluwarsa tetap mengikuti batas freshness.

Anggaran software 1% berlaku pada masing-masing radio, sehingga gateway harus menghitung semua ACK dan POLL yang dikirimnya. Pada PHY bawaan, persamaan airtime RadioLib 7.8.1 menghasilkan sekitar 133,4 ms untuk telemetry 72 byte dan 87,3 ms untuk ACK 41 byte. Tiga ACK telemetry per menit memakai sekitar 0,44% waktu TX gateway sebelum HELLO, retry dan arsip. Sepuluh ACK memakai sekitar 1,46%, sudah melebihi anggaran software tersebut. Ini hasil perhitungan, bukan hasil pengukuran kapasitas atau jangkauan. Gunakan `getTimeOnAir()` pada PHY sebenarnya, sisakan margin dan naikkan interval station seiring penambahan node. SF lebih lambat mengubah angka itu secara besar.

Scheduler gateway harus memiliki satu pemilik radio dan satu anggaran TX bersama. Dahulukan ACK, gabungkan ACK tertunda yang identik dan jalankan paling banyak satu pengambilan arsip secara global. Terima telemetry biasa di antara fragmen arsip. Station juga dapat menyisipkan satu frame live miliknya yang jatuh tempo atau diminta, sehingga receiver perlu mempertahankan assembly arsip ketika memproses telemetry tersebut. Tidak perlu terus melakukan POLL live bila uplink periodik sudah tersedia. Tampilkan status antrean saat sibuk dan batasi ukurannya. Deadline POLL perlu memperhitungkan contention node sampai 30 detik, duty wait dan layanan arsip, terpisah dari timeout ACK node.

<a id="receiver-implementation-boundaries"></a>

### Kontrak receiver

Inventori gateway memetakan `(ID jaringan, ID node)` ke nama, key dan alamat receiver yang dituju. HELLO valid menjadi kandidat session, kemudian gateway menguji keterjangkauan saat ini dengan POLL live baru yang responsnya berkorelasi sebelum mengganti session aktif. Langkah ini mencegah rekaman HELLO lama langsung dianggap sebagai data online terkini. Sequence POLL per-session harus meningkat dan bertahan ketika gateway restart, misalnya dengan reservasi blok sequence sebelum TX. Jangan mengulang dari `1` ketika node masih mengingat sequence lebih besar pada session yang sama.

ACK berarti frame diterima melalui radio. Status database durable harus dipisah. Gateway perlu outbox lokal yang dapat pulih dari restart, pengiriman backend tanpa duplikasi dan tidak menghapus log station setelah ACK. Energi yang tidak tersedia tidak boleh diubah menjadi nol. Pertahankan UTC, usia sampel dan identitas sumber, serta jangan mengalikan CT/PT kembali pada kWh yang sudah dikonversi node.

Gateway ESP32-C3 memakai satu core aplikasi RISC-V. Penetapan core 1 pada firmware S3 tidak boleh disalin ke C3. Gunakan worker dan antrean terbatas pada core aplikasi yang didukung. GPIO gateway perlu disesuaikan dengan board serta modul C3 sebenarnya.

Tes software memeriksa tiga node beralamat, penolakan node/session lain, ACK terlambat untuk frame aktif dan batas contention. RF banyak node, tabrakan, scheduler gateway, pemutusan daya dan pengiriman backend tetap perlu diuji pada perangkat. [Prompt gateway](#c3-gateway-handoff) memuat implementasi dan bukti pengujian yang diperlukan.

<a id="esp32-s3-channel-sensing-update-wire-v1-unchanged"></a>

### CAD pada node ESP32-S3 (tanpa mengubah protokol v1)

[PR node #5](https://github.com/gedxxe/esp32-modbus-energy/pull/5) menggunakan Channel Activity Detection (CAD) SX1262 nonblocking sebelum uplink HELLO, TELEMETRY dan CHECKPOINT. Ketika kanal terdeteksi sibuk, frame yang sama ditunda menggunakan random backoff terbatas, tanpa mengganti session, sequence maupun HMAC paket yang sudah ada. Gateway ESP32-C3 memprioritaskan ACK dan melakukan CAD untuk POLL. Frekuensi sumber tetap **915 MHz** dengan TX power terkonfigurasi **14 dBm**. CAD mengurangi collision yang dapat dideteksi, tetapi tidak dapat menjamin bebas interferensi atau hidden-node collision. Uji RF empat node fisik masih diperlukan.

<a id="lora-application-payload"></a>

## Payload aplikasi LoRa

Payload aplikasi v1 membawa rekaman meter dalam slot DATA Adaptive-LoRa v7 yang dapat dipilih dan menggunakan byte versi aplikasi sendiri. Energy Station wire v1 memiliki jenis serta tata letak frame tersendiri. [Codec aplikasi](../../firmware/include/lora_app_payload.h)

<a id="payload-budget"></a>

### Batas ukuran payload

Batas aplikasi tetap 32 byte. Frame internal berukuran maksimum 96 byte dengan header 28 byte dan awalan empat byte.

Konstanta firmware `PAYLOAD_CEILING` merupakan kontrak antar-repositori dan harus sesuai dengan `multiclient::kBenchPayloadBytes` pada build gateway. Perbarui konstanta dan spesifikasi ini bersamaan jika nilai pada gateway berubah. Frame DATA secure wire v7 yang dikirim melalui radio berukuran 48 byte ditambah panjang payload aplikasi, termasuk tag autentikasi 16 byte. Lihat `src/common/protocol/multiclient_protocol.h:112` dan `src/common/protocol/secure_wire.h:9`.

ACK Adaptive-LoRa mengonfirmasi penerimaan di gateway. Penyimpanan di website memerlukan hasil pengiriman tersendiri. Format ini tidak memuat pembacaan gas langsung. Heartbeat tautan memakai rekaman status stasiun. Saat idle, pencarian arsip Adaptive menargetkan interval 15 detik.

<a id="binary-layout"></a>

### Susunan biner

Semua kolom multibyte menggunakan little-endian. `f32` dan `f64` menyimpan nilai IEEE 754 binary32 dan binary64. Setiap jenis dimulai dengan tiga byte yang sama.

| Offset | Tipe | Kolom | Nilai |
| ---: | --- | --- | --- |
| 0 | u8 | Magic | `0x4D` |
| 1 | u8 | Versi | `1` |
| 2 | u8 | Jenis | `1` checkpoint listrik, `2` telemetri listrik, `3` rekaman gas per jam, `4` status stasiun |

| Jenis | Kolom setelah jenis (offset byte) | Total byte |
| --- | --- | ---: |
| Checkpoint listrik | `u8 profil` (3), `u8 slot` (4), `u16 hari WIB` (5), `u8 offset awal` (7), `u8 offset tangkap` (8), `f64 energy_kwh` (9) | 17 |
| Telemetri listrik | `u8 profil` (3), `u8 flags` (4), `u32 ID boot` (5), `u32 nomor urut` (9), `u32 captured_utc` (13), `f64 energy_kwh` (17), `f32 current_a` opsional (25) | 25 atau 29 |
| Rekaman gas per jam | `u8 jam UTC` (3), `u16 hari UTC` (4), `u8 offset awal` (6), `u8 offset tangkap` (7), `f64 total_nm3` (8), `f32 temperature_c` (16), `f32 pressure_kpa` (20), `f32 actual_m3h` (24), `f32 standard_nm3h` (28) | 32 |
| Status stasiun | `u8 profil` (3), `u8 flags` (4), `u32 ID boot` (5), `u32 nomor urut` (9), `u32 device_fingerprint` (13) | 17, atau 13 dari pengirim lama |

Bit 0 hingga 3 pada status menandakan meter merespons, bacaan masih baru, jam valid, dan HTTPS online. Bit 4 hingga 7 harus nol. Gateway mencocokkan fingerprint dengan kartu website. Status dikirim sebagai heartbeat tanpa event ingest website.

Fingerprint adalah CRC-32 IEEE dari byte ASCII `IOT_DEV_DEVICE_ID` dalam header credential yang disertakan saat kompilasi. Jika header tidak ada, nilainya nol. Encoder selalu mengirim 17 byte. Decoder menerima heartbeat lama sepanjang 13 byte dengan nilai fingerprint nol. CRC untuk `dev_source` adalah `7c98d70e`. Lihat [vektor biner](../lora-app-payload-v1-vectors.json).

Profil listrik memakai [ID profil listrik](#meter-profiles) yang valid dan tetap, termasuk ID profil historis. Slot checkpoint listrik adalah `0..9`, dan harinya memakai `CaptureDay.number` dalam WIB. Profil gas tersirat sebagai `gas-turbine`. Indeksnya adalah jam UTC `0..23`, dan harinya diperoleh dari epoch jadwal jam UTC dibagi 86.400. Codec memeriksa kedua nomor hari terhadap rentang kalender yang sudah berlaku, dengan nomor hari terakhir 47.481. Encoder memeriksa nomor hari sebelum mengubahnya menjadi `u16`.

Waktu checkpoint dipulihkan dengan menambahkan offset detik ke `captureTarget(day, slot)` untuk listrik atau `hourAt(day, hour)` untuk gas. Kedua offset harus berada dalam rentang 0 sampai 5 detik. Waktu tangkap harus sama dengan atau sesudah waktu awal, dengan selisih paling banyak dua detik. Telemetri membawa detik epoch UTC absolut. ID boot dan nomor urut harus bukan nol. Bit 0 bernilai satu jika arus tersedia, dan bit flag lainnya harus nol. Format ini tidak memiliki byte cadangan.

Codec memeriksa panjang yang tepat sesuai jenis dan flag. Energi, arus jika ada, dan volume total gas harus berhingga. Arus juga harus dapat disimpan sebagai binary32. Formatter gas mengabaikan pengukuran opsional yang tidak berhingga. Pembentuk event website menerapkan aturan penerimaan dan pemformatan yang sudah berlaku.

<a id="gateway-identity-and-website-delivery"></a>

### Identitas gateway dan pengiriman ke website

Gateway menyimpan pemetaan eksplisit untuk setiap ID klien LoRa yang terautentikasi.

| Kolom pemetaan gateway | Sumber |
| --- | --- |
| ID klien LoRa | Identitas pengirim Adaptive-LoRa yang dikonfigurasi |
| `device_id` | Pendaftaran perangkat pencatat di website |
| `meter_id` | Pendaftaran meter yang dipasangkan di website |
| `meter_profile` | Kunci profil website. Nilainya harus sesuai dengan ID profil listrik atau profil gas yang tersirat. |

Konfigurasikan pemetaan ini di gateway. Gateway tidak boleh menurunkan pengenal website dari payload, ID klien LoRa, MAC pabrik, atau slave ID Modbus.

Website memvalidasi request, membentuk ulang event dengan urutan kunci tetap, lalu menghitung hash dari `JSON.stringify` atas objek hasil normalisasi. Spasi dan urutan kunci dalam request tidak memengaruhi hash. Nilai tetap harus sama, termasuk ID, timestamp, string desimal dengan enam angka pecahan, serta ada atau tidaknya pengukuran opsional. Untuk `device_id` dan `event_id` yang sama, website mengembalikan 200 dengan tanda duplikat jika hash cocok dan 409 `EVENT_CONFLICT` jika hash berbeda. Lihat commit website `77a0cca70b00db886c3b8d6baf71707ee204e7b0`, `iot-contract.js:165-247,249-338`, dan `server/iot.js:88-97,162-172`.

Untuk checkpoint listrik dan gas, kolom yang dikirim mempertahankan nilai yang diperlukan untuk menghasilkan JSON HTTPS perangkat yang identik hingga ke tingkat byte. Kedua jalur menghasilkan nilai normalisasi yang sama untuk pembacaan dan pemetaan yang sama. Untuk telemetri, pembandingan memakai pembentuk event yang sama setelah arus dibulatkan ke binary32, lalu dikonversi ke double sebelum diformat. String desimal hasilnya dapat berbeda dari nilai double asli pada perangkat. Perangkat tidak boleh memakai pasangan ID boot dan nomor urut yang sama pada kedua jalur karena hal itu akan memakai ulang `live_<boot>_<seq>` dan dapat memicu 409. Stasiun menetapkan bit tertinggi ID boot LoRa ke 1 dan ID boot HTTPS ke 0. Gateway meneruskan identitas yang diterima.

[Vektor kanonis](../lora-app-payload-v1-vectors.json) memuat heksadesimal, jumlah byte, dan JSON website yang persis untuk kedua jenis checkpoint dan kedua varian telemetri.

<a id="adaptive-lora-protocol"></a>

## Protokol Adaptive-LoRa

Stasiun dapat mengirim rekamannya lewat protokol terjadwal Adaptive-LoRa sebagai pengganti Energy Station wire v1. Adaptive-LoRa adalah protokol riset berbasis slot waktu: gateway memancarkan beacon bertanda tangan, setiap client meminta slot, gateway memberikannya, client mengirim DATA terenkripsi, lalu bitmap bertanda tangan mengonfirmasi apa yang diterima. Sisi gateway berada di repositori Adaptive-LoRa yang terpisah.

<a id="how-it-fits-in-the-firmware"></a>

### Posisinya di firmware

Hanya satu protokol yang dapat memegang SX1262. Saat boot, core 1 membaca pilihan protokol sebelum membuat task radio. Jika Adaptive dipilih, wire v1 hanya memiliki status nonaktif. Konfigurasi Adaptive yang tidak valid tidak mengaktifkan radio lain. Untuk menghapus credential, simpan Energy Station v1 lalu restart terlebih dahulu. Pengaturan yang baru disimpan belum mengganti task yang aktif.

| Bagian | Core | Tanggung jawab |
| --- | --- | --- |
| `adaptive_lora_link.cpp` | 0 | SX1262, interrupt DIO1, pelacakan beacon, timing slot, tanda tangan dan enkripsi melalui `RadioDriver`, `SecureLink` dan `MulticlientLink` dari upstream |
| Bagian Adaptive di `main.cpp` | 1 | Catatan protokol, penyimpanan credential, pembacaan arsip, pemilihan rekaman, cursor pengiriman |
| `adaptive_lora_sender.h` | 1 | Aturan penawaran, pengulangan dan penghentian, diuji secara native |
| `adaptive_lora_web.cpp` | 0 | Route dashboard dan objek status `adaptiveLora` |

Core 0 tidak pernah membuka NVS. Core 1 membaca credential sekali saat boot, memvalidasinya, lalu menyerahkan salinannya ke task radio. Di sana adapter penyimpanan di memori menyajikannya ke loader `NvsConfigStore` dan `SecureLink` dari upstream, yang tetap menjadi penentu apakah credential dapat dipakai. Task radio berjalan pada prioritas 5 agar handshake HTTPS dan pekerjaan dashboard di core 0 tidak menunda slot, dan task ini memberi giliran setiap milidetik. Waktu selesai interrupt dicatat oleh driver upstream, sehingga periode polling ini tidak menggeser timing slot.

<a id="what-the-station-sends"></a>

### Apa yang dikirim stasiun


<p align="center"><img src="../assets/adaptive-lora-sequence.svg" alt="Pertukaran beacon, permintaan slot, grant, data terenkripsi, dan bitmap dengan profil yang sama." width="920"></p>
<p align="center"><sub><b>Gambar 8.1</b> Bitmap bertanda tangan dari gateway mengonfirmasi penerimaan sebelum stasiun menyimpan kursor pengiriman persisten.</sub></p>


Setiap slot DATA LoRa membawa satu [payload aplikasi v1](#lora-application-payload) berukuran paling besar 32 byte, yaitu batas per client pada build upstream.

- **Mode power** mengirim setiap checkpoint yang memenuhi kontrak pengiriman setelah cursor pengiriman, mulai dari yang tertua, dalam jendela 30 hari yang sama dengan uploader HTTPS.
- **Mode gas** mengirim setiap rekaman gas per jam setelah cursor, dalam masa simpan gas 62 hari.
- **kWh live** pada mode power memakai alih jalur otomatis secara bawaan. HTTPS diutamakan selama Wi-Fi, jam pengiriman dan website siap. Saat Wi-Fi putus atau pengiriman HTTPS gagal, stasiun memakai Adaptive-LoRa jika tersinkron. HTTPS terus mencoba dan kembali diutamakan setelah berhasil. Rekaman durable didahulukan dan boleh dikirim lewat kedua jalur. Opsi `always` dan `off` hanya mengatur kWh live lewat LoRa.

Setelah gangguan melampaui jendela 30 hari untuk listrik, kedua pengunggah melanjutkan pemindaian dari hari tertua dalam jendela. Kursor maju setelah ACK untuk rekaman yang benar-benar dikirim.

Rekaman durable tetap dalam proses sampai bitmap bertanda tangan dari gateway menandainya diterima. Baru setelah itu stasiun menulis cursor pengiriman dengan penulisan LittleFS dua bank yang diverifikasi. Hasil missing atau unknown membuat byte yang sama ditawarkan lagi setelah 15 detik, sehingga rekaman tidak pernah terlewat karena hasil radio. Tiga penolakan `NOT_ADMITTED` berturut-turut menghentikan pengiriman dengan `payload_not_admitted`, yang berarti build gateway mengumumkan budget payload lebih kecil dari yang diharapkan stasiun. kWh live adalah snapshot dan dibuang alih-alih diulang.

Rekaman yang diterima berarti callback penerima di gateway sudah mengambilnya. Hal itu belum membuktikan website sudah menyimpannya, sehingga gateway harus menyimpan dan meneruskan rekaman secara idempoten. JSON checkpoint dan gas per jam yang dibangun dari payload identik byte demi byte dengan body HTTPS milik stasiun, sehingga rekaman yang sampai ke website lewat kedua jalur tetap tersimpan satu kali. Event ID kWh live berbeda menurut jalurnya: boot ID LoRa memiliki bit teratas bernilai 1 dan boot ID HTTPS bernilai 0.

<a id="read-the-status"></a>

### Membaca status

`/api/status` melaporkan `adaptiveLora`. Kolom yang paling berguna tercantum di bawah.

| Kolom | Arti |
| --- | --- |
| `activeStack`, `storedStack`, `rebootRequired` | Protokol yang sedang dipakai, protokol setelah reset berikutnya, dan apakah keduanya berbeda |
| `credential.stored`, `credential.error` | Apakah credential client yang valid tersimpan, dan alasannya jika tidak |
| `link.phase` | `off`, `config_error`, `radio_error`, `searching`, `online` atau `stale` |
| `link.error` | Error loader upstream, misalnya `security_invalid_record` |
| `link.gatewayAgeMs`, `link.rssi`, `link.snr`, `link.dataSf` | Umur dan kualitas frame gateway terakhir serta spreading factor DATA saat ini |
| `delivery.stream`, `delivery.cursorDay`, `delivery.cursorIndex` | Arsip yang dikirim dan rekaman terakhir yang dikonfirmasi |
| `delivery.offered`, `accepted`, `retried` | Penghitung penawaran sejak boot |
| `delivery.transport` | Jalur utama `HTTPS` atau `LoRa`. Nilai kosong berarti kedua jalur belum siap. |
| `delivery.httpsAgeS`, `delivery.loraAgeS` | Detik sejak keberhasilan terakhir di website dan ACK bitmap gateway. Kolom muncul setelah jalur itu berhasil untuk pertama kali. |
| `delivery.error` | `archive_read_retry`, `archive_corrupt_needs_review`, `archive_window_exceeded`, `payload_not_admitted` dan sejenisnya |
| `link.stackFreeMin` | Sisa stack terendah task radio dalam byte |

<a id="fixed-radio-settings"></a>

### Profil radio

Kedua sisi harus memakai profil RF yang sama, BW 125 kHz, kontrol SF9, DATA SF7 sampai SF10, CR 4/5, preamble 8, sync 0x12 dan CRC dua byte. Profil yang tidak lengkap menonaktifkan radio.

<a id="build-dependency"></a>

### Dependensi build

Eksperimen memakai Adaptive-LoRa 0.3.0-alpha.1, wire 7, jadwal 4. Lihat [FRESHNESS / ROTATION](../engineering/LORA_EXPERIMENTAL_V0_1_0.md).

<a id="limits-of-the-current-evidence"></a>

### Batas bukti saat ini

Semua hasil berasal dari host test dan build firmware. Belum ada pertukaran RF antara firmware ini dan gateway Adaptive-LoRa fisik yang tercatat, dan penerusan dari gateway ke website adalah langkah terpisah di repositori Adaptive-LoRa. NVS bawaan tidak terenkripsi, sehingga siapa pun yang memiliki akses fisik ke flash dapat membaca kunci client, sama seperti credential lain di board ini.

<a id="station-records"></a>

### Catatan di stasiun

Tiga catatan kecil menyiapkan stasiun untuk client Adaptive-LoRa. Ketiganya didefinisikan dan diuji di [`adaptive_lora_store.h`](../../firmware/include/adaptive_lora_store.h), dan runtime di atas memakainya.

**Pilihan stack.** Dua bank NVS, `lstk_a` dan `lstk_b` di namespace `fort`, menyimpan stack LoRa yang dipilih, kebijakan telemetry dan interval telemetry, masing-masing dengan penghitung generasi dan checksum. Bank valid yang paling baru dipakai. Jika belum ada catatan, stasiun tetap memakai Energy Station wire v1. Jika catatan ada tetapi tidak satu pun dapat dibaca, stasiun juga tetap memakai wire v1 dan melaporkan kerusakannya, sehingga catatan yang rusak tidak pernah memindahkan radio ke Adaptive-LoRa secara tidak sengaja.

| Kolom | Nilai | Bawaan |
| --- | --- | --- |
| Stack | wire v1, Adaptive-LoRa v7 | wire v1 |
| Kebijakan telemetry | mati, hanya saat HTTPS offline, selalu | hanya saat HTTPS offline |
| Interval telemetry | 10 sampai 1440 menit | 10 menit |

**Credential client.** Unggah hanya CSV client skema 3 dan AL08. Core 1 menyimpan kedua blob sekaligus dalam `alora_sec/client4` dan batas sesi dalam `floor4`. Data lama tetap tersedia untuk rollback. Perintah hapus menghapus kedua versi. Jangan unggah CSV gateway.

**Cursor pengiriman.** Catatan 24 byte mengingat catatan durable terakhir yang diterima link Adaptive-LoRa, terpisah untuk checkpoint power dan rekaman gas per jam. Catatan ini menyimpan stream, hari, slot atau jam, nomor urut dan identitas credential, yaitu gabungan network, gateway dan node ID dengan generasinya. Cursor yang ditulis dengan credential lain diabaikan, sehingga credential baru memulai riwayat pengirimannya dari awal. Website menghapus duplikat event durable yang dikirim ulang berdasarkan `device_id` dan `event_id`, sehingga pengulangan tersebut aman.

Cursor diserialisasi dalam little-endian. Record yang sah harus memakai stream serta identitas credential yang sama, nomor urut bukan nol, dan pasangan hari serta indeks yang valid.

| Offset | Kolom |
| --- | --- |
| 0 sampai 3 | ASCII `LACK` |
| 4 | Versi 1 |
| 5 | Stream (1 listrik, 3 gas) |
| 6 | Slot listrik 0 sampai 9 atau jam gas UTC 0 sampai 23 |
| 7 | Nol cadangan |
| 8 sampai 11 | u32 hari (WIB untuk listrik, UTC untuk gas) |
| 12 sampai 15 | u32 nomor urut |
| 16 sampai 19 | u32 identitas credential |
| 20 sampai 21 | Nol cadangan |
| 22 sampai 23 | u16 CRC atas byte 0 sampai 21 |

Pemindaian pengiriman melewati file yang tidak ada, titik yang belum tercatat, serta record yang gagal dienkode atau gagal permanen terhadap kontrak payload. Record yang tidak dapat dikirim tetap tersimpan lokal dan menambah `skippedInvalid`. File sibuk menghasilkan `archive_read_retry`, sedangkan arsip listrik atau gas yang korup menghasilkan `archive_corrupt_needs_review` atau `gas_archive_corrupt_needs_review`. Listrik memakai jendela 30 hari mundur dari hari terbaru (31 tanggal termasuk hari terbaru) dan melaporkan `archive_window_exceeded` jika cursor keluar dari jendela. Gas melanjutkan dari hari tersimpan tertua jika cursor berada di luar ring 62 hari. Kondisi tersebut tidak membuat ACK semu atau menulis ulang histori.

Provisi menghasilkan `gateway-1.csv` dan satu `client-<id>.csv` per stasiun. Jika gateway bernomor 1, ID klien dimulai dari 2. Simpan file gateway dan klien secara privat, lalu ikat tiap klien terautentikasi ke pengenal website yang dijelaskan di atas. Record gateway dan stasiun memiliki role berbeda dan stasiun hanya menerima role klien.

<a id="c3-gateway-handoff"></a>

## Serah terima ke pengembang gateway C3

Kontrak ini mengikuti station Heltec dengan wire version Energy Station v1, tetap cocok dengan 3.4.0. Periksa source sebenarnya dan test vector ketika mengerjakan gateway. Teks firmware `3.4.0` pada fixture HELLO publik lama sengaja dipertahankan dan tidak mengubah versi protokol.

<a id="target-and-sources"></a>

### Target dan sumber

Buat firmware gateway PTMP ESP32-C3 + SX1262 raw-LoRa pada repository `gedxxe/esp32-modbus-energy-gateway` yang terpisah sampai siap compile. Project node Midea Energy Station ESP32-S3 menjadi referensi interoperabilitas read-only, bukan target build gateway.

Gunakan source stasiun sebagai referensi interoperabilitas. Mulai dari [kontrak wire v1](#lora-wire-protocol) serta [topologi PTMP](#lora-point-to-multipoint), lalu baca [lora_protocol.h](../../firmware/include/lora_protocol.h), [checkpoint_log.h](../../firmware/include/checkpoint_log.h), [energy.h](../../firmware/include/energy.h), [clock_guard.h](../../firmware/include/clock_guard.h), [MeterProfiles.h](../../firmware/lib/FortMeter/src/MeterProfiles.h), dan [lora_service.cpp](../../firmware/src/lora_service.cpp). Gunakan [vektor software v1](../lora-v1-vector.json) dan [pemeriksa vektor](../../tools/check_lora.py) saat integrasi. [Pengaturan radio stasiun](MANUAL.md#raw-lora-and-antenna) · [Wi-Fi Enterprise](MANUAL.md#enterprise-wifi)

Periksa board C3, modul radio, GPIO, SDK dan tooling sebenarnya sebelum menentukan wiring. Pin framework yang kompatibel serta RadioLib 7.8.1. Aplikasi C3 memakai satu core performa tinggi. Jangan menyalin affinity core 1, asumsi PSRAM, GPIO, polling Modbus, OLED atau RGB/RMT S3. Buat tabel pin serta SVG setelah memeriksa board/modul. TCXO dan RF switch mengikuti rangkaian modul gateway, bukan asumsi bahwa seluruh SX1262 memakai TCXO dan sakelar RF yang sama.

Topologi terdiri dari beberapa station S3 menuju satu gateway C3 di kantor, kemudian Wi-Fi menuju backend yang dapat dikonfigurasi. Gunakan raw LoRa, bukan LoRaWAN, mesh, receiver broadcast saja, teks atau JSON melalui RF. Default carrier 915 MHz dapat diedit. Default PHY ialah 125 kHz, SF7, CR4/5, preamble 8, sync logis 0x12, explicit header, IQ normal dan CRC LoRa. Ikuti semantik sync byte RadioLib pada node. Radio nonaktif sampai dikonfigurasi. Dokumentasikan batas wilayah instalasi tanpa mengganti default pemilik secara diam-diam.

<a id="inventory-and-authenticated-sessions"></a>

### Inventori dan sesi terautentikasi

Buat inventori gateway terbatas, awalnya 16 entri dengan konstanta kapasitas yang jelas. Setiap entri berisi ID jaringan, ID node unik, nama, key per-node 32 byte bukan nol, status enabled dan catatan commissioning. Default ID gateway 1, ID jaringan 1, contoh node 2, 3 dan 4. Alamat node dan gateway wajib berbeda. Slave ID Modbus, profile ID serta saved-meter ID lokal hanyalah metadata dan tidak menjadi source ID radio. Jangan tampilkan key dalam log, status JSON atau browser storage. Konfigurasi key memakai dashboard lokal yang terotorisasi, seperti station melalui antarmuka AP atau client. Key tetap tidak boleh masuk status maupun log.

Implementasikan codec biner Energy Station v1 sesuai source, dengan little endian eksplisit tanpa cast struct native. Header 24 byte, payload maksimal 112, tag 16 dan total maksimal 152. Verifikasi 16 byte pertama HMAC-SHA256 atas header dan payload secara constant time sebelum menerima frame. Periksa magic, versi, reserved, panjang, jaringan, sumber, tujuan, session dan tipe. Lookup key harus terbatas serta menolak node tak dikenal/nonaktif. Protokol saat ini mengautentikasi plaintext. Jangan diam-diam menambah enkripsi atau layout baru yang tidak dikenali node.

Dukung HELLO=1, ACK=2, TELEMETRY=3, POLL=4 dan CHECKPOINT=5. ACK membalik alamat, mempertahankan jaringan dan session node, menyalin sequence tepat dari paket asal serta membawa satu byte tipe yang diakui. Jangan membuat session gateway atau menambah sequence pada ACK tersebut. Duplikat valid mendapat ACK lagi tanpa penyimpanan ganda. ACK node/session/tipe lain tidak boleh menyelesaikan transaksi yang berbeda.

Pertahankan candidate/current session per node. HELLO bertanda tangan benar menjadi kandidat dan belum membuktikan keterjangkauan terkini setelah replay atau reboot receiver. Balas ACK, lalu lakukan POLL live baru dan periksa respons terautentikasi yang berkorelasi sebelum mengganti session aktif. Data lama tetap tersedia selama kandidat belum terbukti. Batasi laju kandidat serta tolak promosi data/session kedaluwarsa. Sequence POLL gateway harus meningkat dalam session node yang sama dan bertahan saat restart, menggunakan reservasi blok ber-CRC yang ditulis sebelum TX. Jangan mulai ulang dari 1 jika node masih mengingat sequence lebih besar. Tangani kehilangan state sequence secara eksplisit, tanpa menebak angka.

<a id="radio-scheduling-and-record-collection"></a>

### Penjadwalan radio dan pengumpulan rekaman

Radio dimiliki worker nonblocking dengan antrean terbatas. ISR hanya mengubah flag IRQ. Kembali RX setelah TX_DONE. Batasi tunggu BUSY, reset/startup, antrean ACK, retry dan operasi jaringan. Satu SX1262 menerima satu PHY terpilih dan tidak dapat RX saat TX. Gunakan satu anggaran airtime gateway bagi seluruh ACK serta POLL. ACK diprioritaskan, ACK tertunda identik digabung, pekerjaan usang kedaluwarsa dan permintaan opsional dibagi round-robin. Utamakan telemetry periodik pasif dibanding POLL live berulang. Jalankan satu transfer arsip global sambil menerima uplink lain di antara fragmen. Polling tidak membungkam kiriman mandiri node dan bukan TDMA bebas tabrakan. Hitung kapasitas dari airtime frame sebenarnya dengan margin. Default ACK node 10 detik, contention TX pertama bisa 30 detik, dan ACK terlambat hanya diterima saat frame identik masih aktif. Deadline POLL tidak sama dengan deadline ACK.

Dekode payload telemetry 32 byte persis, termasuk korelasi request, UTC perangkat, usia sampel, flag validitas, profile ID immutable, saved-meter ID lokal, hari WIB, revision dan kWh IEEE754 binary64. Nilai hilang/kedaluwarsa tetap unavailable, bukan nol. Simpan waktu terima gateway terpisah dari waktu node. Jangan mengalikan CT/PT lagi dan jangan menjadikan nilai live sebagai checkpoint terjadwal.

POLL mode 0 meminta live dan mode 1 meminta checkpoint. Hari nol memilih hari capture node saat ini. Request lima byte berisi mode serta hari little endian. Pakai session node saat ini dan sequence POLL baru yang meningkat. Cocokkan respons dengan jaringan, node, session dan request. Hari yang tidak tersedia saat ini tidak mengirim fragmen. Tampilkan timeout/unavailable, bukan record kosong yang berhasil.

Rakit CHECKPOINT memakai header fragmen 12 byte, chunk maksimal 100 byte dan ukuran akhir tepat 446. Periksa batas, overlap dan kesamaan byte duplikat sebelum menerima urutan ulang. Hentikan transfer parsial saat session berubah atau timeout terbatas. Node dapat menyisipkan telemetry live miliknya di antara fragmen. Proses telemetry tanpa mereset assembly arsip yang berkorelasi. Satu transfer adalah snapshot beku. Balas ACK pada fragmen yang diterima, kemudian jalankan CRC serta validasi semantik sesuai checkpoint_log.h sebelum menerbitkan record hari. Pertahankan sepuluh jadwal WIB, timestamp request/response, nilai recorded immutable dan ID sumber/rasio. Gunakan decoder pure yang disediakan beserta dependensinya bila sesuai, dengan lisensi GPL-3.0-only tetap ada. Jangan backfill checkpoint dari telemetry belakangan atau menghitung ulang map meter di gateway.

<a id="durability-and-local-management"></a>

### Durabilitas dan pengelolaan lokal

Pisahkan status penerimaan radio, pengumpulan durable lokal dan pengiriman backend. Buat outbox lokal ber-CRC dengan verified write, recovery restart dan retensi terbatas. Jangan memformat storage gagal otomatis atau menyebut antrean RAM durable. ACK bukan bukti commit database dan node tetap menyimpan record setelah ACK. Gateway yang crash dapat meminta hari tersebut kembali. Backend harus idempotent berdasarkan jaringan/node, hari/revision dan identitas capture/sumber. Retry tidak boleh menggandakan energi atau menimpa titik lengkap dengan versi lama. Definisikan schema payload serta endpoint HTTPS yang dapat dikonfigurasi tanpa mengarang URL atau kredensial server. Backend tidak tersedia tidak boleh menghentikan radio.

Sediakan AP/client/dual dan scan Wi-Fi tanpa SSID perusahaan hardcoded. Dukung Personal serta PEAP/EAP-MSCHAPv2 opsional melalui API resmi SDK terpin. Pertahankan validasi chain/tanggal sertifikat, public CA bundle default, private CA opsional dan nama DNS sertifikat opsional. Identity mengikuti username kecuali diedit sengaja. Jangan mematikan validasi atau mewajibkan unggah sertifikat tanpa alasan. Kredensial baru hanya melalui AP terlindungi. Setiap form menampilkan feedback submit/progress/error di dekat tombol. Sediakan pengaturan jam lokal yang disengaja sebelum Enterprise/TLS jika waktu tepercaya belum tersedia. Jangan menganggap C3 memiliki DS3231, NVS berisi waktu terkini atau SNTP dapat berjalan sebelum autentikasi Wi-Fi. Bootstrap waktu lewat radio harus memakai node berwenang yang terautentikasi serta terbukti fresh, dengan kebijakan eksplisit.

Buat dashboard English/Indonesia yang ringkas untuk inventori node, RF, session/pairing, waktu/usia data, nilai, pengambilan checkpoint, outbox/backend, RSSI/SNR, counter ACK/retry/auth/CRC dan log terbatas. Bedakan configured, inisialisasi chip, pertukaran radio terautentikasi, freshness data serta durability database. Representasi animasi harus jelas merupakan skema bila bukan pengukuran fisik.

<a id="gateway-verification-and-deliverables"></a>

### Verifikasi dan hasil gateway

Selesaikan verifikasi sebelum packaging: compile C3 sebenarnya, vector codec/HMAC publik, tiga node/key independen, penolakan node asing/replay, ACK terlambat/duplikat, reservasi sequence melewati reset, challenge candidate session, telemetry bersamaan satu transfer arsip, korupsi/urutan ulang fragmen, fault power-loss outbox, backend putus/idempotence serta tes web dari byte hasil build untuk kedua bahasa. Pisahkan mock software dari uji RF/daya yang masih pending. Serahkan source, dependency terpin, SVG/netlist, catatan kompatibilitas, langkah setup dan binary tervalidasi dengan manifest. Jangan mengklaim pairing lapangan, jangkauan atau kehilangan data nol tanpa bukti hardware.

Hasil pekerjaan gateway perlu menyebut target, framework, versi kontrak dan pemeriksaan yang benar-benar selesai. Uji hardware pertama memakai satu node sebelum menambah dua lainnya. [Panduan PTMP](#lora-point-to-multipoint) menjelaskan pengaturan ID dan langkah operator.
