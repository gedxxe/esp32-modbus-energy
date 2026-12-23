# Validasi Heltec V3.4

[Bahasa Inggris](../VALIDATION.md) · **Bahasa Indonesia**

## 2026-12-23 · Client 4.2.0-rc.14 di papan uji

Satu papan Heltec V3.4 cadangan di meja menjalankan image rc.14 yang dibangun dari `171f09a`, pada salinan
penyimpanan `flow-02` tanggal 22 Desember, tanpa DS3231 dan tanpa meter RS485. Papan memakai Wi-Fi
enterprise dan website uji di laptop yang memakai validator website sebenarnya. Nilai dibaca dari baris
serial dan dari website uji. Ini bukti papan uji untuk image ini saja.

**Mode meter.** Dengan pengaturan yang dihapus, papan memilih mode gas dari kartunya, dengan slave 1 dan
9600 baud, dan tidak mencetak pesan mode yang salah. Dengan mode daya tersimpan, papan menyebut mode gas
sebagai mode yang harus dipilih. Dalam 11 menit berikutnya website menerima 45 heartbeat, tidak ada
pembacaan yang terkirim, dan stasiun tidak berpindah ke LoRa. Setelah mode gas disimpan lagi, rekaman tiba
tanpa restart: 3 rekaman per jam dan 6 titik tren dalam 30 detik. Percobaan sebelumnya untuk langkah ini
tidak dihitung, karena website uji berhenti akibat kesalahan pengujian.

**Rekaman yang ditolak.** Website menolak tiga rekaman per jam dengan 409, 400, dan 413. Masing-masing
disisihkan dan rekaman berikutnya menyusul. Jawaban 401 dan 503, jawaban yang menggantung, dan koneksi
yang terputus tidak menyisihkan apa pun, dan pengiriman berlanjut sendiri setelah masing-masing gangguan.
Lebih dari sepuluh menit setelah penolakan pertama, stasiun masih memakai Wi-Fi. Daftar berisi tiga
rekaman itu bertahan setelah restart, lalu website menerima ketiganya. Di akhir, website menyimpan seluruh
35 rekaman per jam tanpa celah atau duplikat, dan tidak ada yang dibuang. Pengujian berakhir dengan 84
dari 415 titik tren terkirim, sehingga pengiriman seluruh antrean tren belum ditunjukkan untuk image ini.
Ketika website menolak setiap rekaman, stasiun menyisihkan 16 rekaman, melaporkan daftar penuh, dan
menunggu pada rekaman berikutnya.

**Server waktu dan rekaman dari masa depan.** Alamat yang disetel lewat USB tersimpan, dipakai setelah
restart, dan dapat dihapus lagi. Dalam pengujian kedua, jam disetel ke 22 Desember pukul 00.05, sebelum 19
dari 35 rekaman per jam yang tersimpan. Website menerima 16 rekaman yang waktunya sudah lewat dan tidak
menerima yang lain. Setelah jam benar, 19 rekaman lainnya menyusul tanpa duplikat.

**Memori.** Heap bebas terendah selama pengiriman adalah 75.272 byte. Tidak ada kegagalan memori, restart
yang tidak direncanakan, atau crash dalam pengujian ini.

**Kesalahan pengujian.** Tiga pemeriksaan pada pengujian pertama dengan jam yang salah gagal. Setelah
restart kedua, stasiun kemungkinan besar mengambil waktu sebenarnya dari server waktu bawaan, sedangkan
website uji tertinggal sekitar satu hari. Stasiun kemudian mengirim heartbeat dan menahan rekamannya. Hal
ini disimpulkan, karena tidak ada baris yang mencetak nilai jam. Setelah jam website benar, 15 dari 35
rekaman per jam tiba dalam 150 detik yang disediakan pemeriksaan itu.

**Belum ditunjukkan di papan.** Penawaran ulang daftar penuh berisi 16 rekaman setelah restart, jam yang
dibawa melewati pergantian jalur kirim, dan akhir giliran LoRa setelah 10 menit tanpa Beacon belum diuji.
Reaksi terhadap flash yang rusak, drift NTP selama 72 jam, dan semua hal yang memerlukan meter, 24 jam,
pemadaman listrik, atau stasiun terpasang juga masih terbuka. Lihat pemeriksaan 18 dan 49 sampai 54 pada
[daftar uji papan](../../agentic/workflows/board-checklist.md).

## 2026-12-23 · Client 4.2.0-rc.14, pemeriksaan di host

Pengujian native serta pemeriksaan dokumen, web, dan asal
kode dari `ci.yml` yang tidak memerlukan build firmware lulus pada branch ini dan pada gabungan percobaan
dengan branch pengiriman. Pada gabungan itu, pengujian uploader terhadap setiap jawaban website juga
lulus. `main.cpp` yang berubah lulus pemeriksaan sintaks dengan compiler ESP32-S3, yang bukan merupakan
build firmware. Pemeriksaan 49 sampai 54 pada
[daftar uji papan](../../agentic/workflows/board-checklist.md) mencakup perilaku baru mode meter dan jam.
Entri papan uji di atas memuat hasil image itu sendiri.

## 2026-12-23 · Client 4.2.0-rc.13 di papan uji

Dua papan Heltec V3.4 cadangan di meja menjalankan image rc.13 yang dibangun dari `e9c51ee`, tanpa DS3231
dan tanpa meter RS485. Semua nilai di bawah dibaca dari baris serial. Ini bukti papan uji untuk image ini
saja. Tidak ada yang diukur dengan meter di bus, selama 24 jam, atau di stasiun terpasang.

Image `flow-01` mulai dengan penyimpanan kosong pada website sebenarnya melalui WPA2-Enterprise. Login
802.1X berhasil pada percobaan pertama, jam berasal dari NTP, root CA privat dipasang lewat USB, dan 24
dari 24 heartbeat diterima. Heap saat diam 104.020 byte bebas dengan blok terbesar 51.188 byte, di atas
perhitungan 93.300 hingga 101.200. Selama pengiriman, heap bebas terendah 82.968 byte dan RAM utama
terendah 43.188 byte, dengan `memory_failures=0`. Papan belum memiliki mode meter tersimpan sehingga
berjalan dalam mode daya dan tidak mengirim pembacaan sampai mode gas dipilih. rc.14 memperbaiki hal ini.

Image `flow-02` berjalan pada salinan penyimpanan rc.12 tanggal 22 Desember dengan website uji di laptop
yang memakai validator website sebenarnya. Stasiun memasang dan membaca penyimpanan itu, dengan 415 titik
tren dan rekaman per jam dalam antrean. Dengan satu klien pada access point stasiun, pengiriman menjaga
83.640 hingga 98.456 byte bebas, nilai terendah 75.816, dan 36.036 byte di RAM utama, tanpa kegagalan
memori atau restart yang tidak direncanakan. Dengan 30 % koneksi diputus, tidak ada yang hilang atau
ditolak. Setelah 80 detik `503` dan 80 detik tanpa jawaban, tidak ada yang dibuang dan titik tren
berlanjut sendiri. Di akhir, website uji menyimpan seluruh 35 rekaman per jam dan 415 titik tren dari
penyimpanan itu, tanpa celah atau duplikat.

Image yang sama menunjukkan dua kelemahan yang ditangani rc.14. Rekaman per jam yang dijawab `409
EVENT_CONFLICT` menghentikan aliran per jam pada rekaman itu, dengan percobaan berikutnya setelah 900
detik, sedangkan titik tren berlanjut. Rekaman yang ditolak itu juga dihitung sebagai rekaman yang
menunggu transport, sehingga sekitar sepuluh menit kemudian stasiun restart ke giliran LoRa meskipun
website sehat. Tanpa Gateway, stasiun tidak mengirim apa pun sampai kembali ke Wi-Fi sekitar sepuluh
menit kemudian.

Dalam giliran LoRa itu, dengan satu klien access point, heap bebas 54.348 hingga 54.724 byte, nilai
terendah 35.708, blok terbesar 31.732, RAM utama terendah 284 byte, dan blok terbesar RAM utama 13.812
byte. RAM utama kemungkinan besar terisi oleh login 802.1X, dan permintaan berikutnya diambil dari SRAM
terpisah. Hal ini disimpulkan dari waktu dan ukuran. Tidak ada alokasi yang gagal.

Pemeriksaan [daftar papan](../../agentic/workflows/board-checklist.md) yang memerlukan meter, 24 jam,
pemadaman listrik, atau stasiun terpasang masih terbuka.

## 2026-12-22 · Perbaikan pengiriman dan heap Client, hanya uji host

Rangkaian uji native lulus di Windows dengan GCC, termasuk tiga uji baru untuk pembagian heap, penjadwalan
pengiriman, dan rekaman per jam yang tertunda. Uji tersebut mencakup tepi setiap batas, 100 putaran
permintaan bergantian antara pengiriman dan halaman, 20 percobaan tertunda tanpa perubahan jeda, antrean
209 tren dan 17 rekaman per jam, website yang menolak 50 titik tren, penulisan flash yang gagal, serta
permintaan restart menjelang pergantian jam. File sumber yang berubah juga lulus pemeriksaan sintaks
dengan compiler Xtensa yang dipakai proyek, tanpa menghasilkan kode objek.

Pengujian host atas sumber Mbed TLS yang dipakai proyek dengan buffer dinamis menghasilkan puncak
handshake 14.308 byte untuk rantai RSA-2048 dan 21.948 byte untuk RSA-4096, tanpa konteks TLS, klien HTTP,
dan socket. Penghematan memori di riwayat rilis dihitung dari ukuran objek.

Putaran kedua menambahkan simulasi satu hari percobaan darurat, dengan 703 dari 1.407 sesi membawa rekaman
tersimpan, serta uji file dengan kegagalan membuka, kegagalan membaca status, pembacaan yang terpotong,
kegagalan mengganti nama, dan isi yang rusak. Seratus kegagalan dari setiap jenis pembacaan tidak
melewati satu hari pun, tidak menghilangkan rekaman jam, tidak memulai hari checkpoint kosong, dan tidak
mengubah byte yang tersimpan. Aturan yang menentukan rekaman, percobaan ulang, dan izin memori juga
diganti dengan aturan lama, dan uji terkait kemudian gagal.

Putaran ketiga menyimulasikan gangguan flash. Dengan `EIO` atau `EBADMSG` pada file staging atau file
harian, file itu dipindahkan setelah satu menit dan seluruh 95 rekaman jam berikutnya tersimpan,
sedangkan `ENOMEM` dan `EINVAL` tidak melewati apa pun dalam 100 percobaan selama 25 menit. File harian
yang rusak dengan backup valid tetap menyimpan 239 dari 239 rekaman jam meskipun sudah ada hingga delapan
file `.bad` lama.

Tidak ada firmware yang ditautkan atau di-flash untuk catatan ini. Catatan papan uji tanggal 23 Desember
di atas mengukur image rc.13 yang dihasilkan.

## 2026-12-20 · Baseline pengujian Client LoraExperimental v0.3.0

Client terpasang melaporkan heap bebas 72.692 hingga 72.708 byte di COM8 pada uptime 605 dan 665 detik.
Heap bebas minimum 35.688 byte dan blok bebas terbesar 31.732 byte. Sisa stack minimum task loop dan
akuisisi adalah 7.244 dan 5.076 byte. Task Adaptive tidak aktif. Stasiun melaporkan 11 heartbeat HTTPS
diterima, tanpa kegagalan atau penundaan karena heap, serta blok internal terbesar 31.732 byte sebelum
POST terakhir. Stasiun sedang menunggu bacaan meter. Angka ini mencakup kondisi idle dan heartbeat.
Beban puncak selama PEAP, Modbus, dan radio masih perlu diukur.

Suite native lulus. Pengujian host juga memeriksa pencocokan BSSID, flag PMF yang diumumkan, elemen
RSN terpotong, dan penghentian observer. SDK yang dibangun ulang lulus verifikasi cache PlatformIO pada
12:07 WIB. Keempat berkas SDK yang diverifikasi berubah pada 12:11 WIB saat Client sedang dibangun.
Kompilasi aplikasi berhenti pada pemeriksaan dukungan masa berlaku sertifikat. Firmware pemindaian
masih perlu dibangun, diverifikasi, dan diunggah untuk tiga pemindaian di COM8.

## 2026-12-16 · Audit ulang Client untuk produksi

Suite native pengirim Adaptive-LoRa lulus 209 pemeriksaan, termasuk penambahan waktu tunggu setelah kedua jalur gagal, pemulihan pada salah satu jalur, dan perpindahan dari Wi-Fi saat rekaman belum diterima hingga batas waktunya meski heartbeat baru diterima. Suite native arsip lulus pemeriksaan berkas sementara, promosi arsip, dan operasi tulis yang terputus. Diagnostik tugas kini melaporkan nilai minimum sisa stack dari ESP-IDF dalam byte.

Pemeriksaan perangkat lunak mencakup kebijakan alih jalur dan perilaku arsip. Uji pemilihan, penyimpanan, dan penghapusan meter dengan arsip yang sudah ada pada stasiun, lalu ukur sisa stack pada beban tersebut. Alih jalur saat koneksi gagal, retensi RTC saat restart terkontrol, serta perilaku TLS dan radio juga masih perlu diuji di meja uji.

Pemeriksaan anggaran stack (`tools/check_stack.py`) awalnya menolak meter-acquisition (sisa 768 byte saat promosi arsip gas per jam) dan iot-https-uplink (sisa 640 byte saat POST heartbeat). Kedua stack kini 13 KiB dan setiap tugas menyisakan minimal 1 KiB. Pada Heltec V3.4 tanpa jaringan stasiun yang terjangkau, build yang di-flash meninggalkan giliran Wi-Fi setelah 10 menit ("no healthy website heartbeat within the failure window"), restart ke LoRa, bergabung dengan Gateway yang dipasangkan ulang, dan heartbeat statusnya diterima. Tidak ada meter yang terhubung, sehingga tidak ada telemetri daya yang dikirim.

## 2026-12-16 · Kebijakan alih jalur Client LoraExperimental v0.2.1

Suite native pengirim Adaptive-LoRa lulus 154 pemeriksaan. Pengujian mencakup pemilihan jalur saat dinyalakan, pemulihan mode setelah restart lewat perangkat lunak, pemulihan HTTPS saat Adaptive gagal dimulai, pemeriksaan heartbeat dan rekaman tersimpan, batas 60 menit di LoRa, serta waktu tunda restart saat penghitung milidetik 32-bit kembali ke nol. Pemeriksaan asal-usul seluruh 42 berkas Adaptive-LoRa, dokumentasi, dan pemindaian kredensial pada berkas kerja juga lulus.

Build PlatformIO dengan akses eksklusif lulus untuk `heltec_v3`. PlatformIO melaporkan 136.484 byte RAM statis dan 2.198.053 byte flash.

Entri ini mencatat hasil pemeriksaan perangkat lunak. Perilaku reset, alih jalur Wi-Fi dan LoRa dengan meter nyata, pengiriman dari gateway ke website, dan sisa heap untuk TLS selama pemulihan masih perlu diuji di meja uji.

## 2026-12-16 · Client LoraExperimental v0.2.0

**Uji meja, jalur bergantian.** Client Heltec V3.4 dengan header website office-001 dan credential Adaptive-LoRa tersimpan; Gateway (gw_jre_1, node 2 terikat ke office-001, fingerprint `c3ac4edc`) sengaja ditahan diam di bootloader ROM. Boot LoRa dimulai pukul 15:34:32 dengan runtime Adaptive (32.368 byte) dan HTTPS dijeda. Pukul 15:44:28 stasiun mencatat "switching to Wi-Fi: no Gateway Beacon for 10 min" lalu restart (`RTC_SW_CPU_RST`). Boot Wi-Fi tidak mengalokasikan runtime Adaptive dan memiliki heap bebas 73 KB dengan blok terbesar 31,7 KB. Tiga dari tiga heartbeat diterima tanpa TLS dilewati karena heap; heap bebas minimum 35.232 byte. Website development mencatat office-001 dengan `last_transport=wifi`. Sebelum perbaikan pada entri ini, boot Wi-Fi masih mengalokasikan runtime (bebas 30 KB, blok terbesar 18 KB) dan batas 36 KB melewati setiap percobaan. Untuk jalur kembali, office-001 dinonaktifkan di website development pukul 16:17 sehingga heartbeat gagal (tercatat `heartbeat_transport_failed`, bukan HTTP 401). Pukul 16:27:04 stasiun mencatat "switching to LoRa: no website success for 10 min", restart, lalu boot dalam mode LoRa; kartu langsung diaktifkan kembali. Beacon terautentikasi diterima dalam 30 detik, pengiriman pertama diterima pukul 16:28:40, dan website memperbarui binding node 2 pukul 16:28:15. Baris upstream `V3_SESSION,result=floor_write_failed` memang diharapkan: adapter stasiun mengantrekan floor dan core 1 menulis sesi 945 dengan baca-ulang (tidak ada baris `session floor write failed`). Deduplikasi website dengan meter nyata belum diuji.


Suite native Windows lulus untuk format status stasiun 13 dan 17 byte, fingerprint `dev_source` → `7c98d70e`, JSON checkpoint listrik dan gas per jam yang identik, delapan kombinasi ketersediaan Wi-Fi, website dan LoRa, serta pemisahan ID boot telemetri. Uji mandiri provenance Adaptive-LoRa menolak perubahan satu byte pada sumber upstream. Kontrak dan kedua header firmware bersama identik dengan checkout Gateway.

Bundle dashboard berukuran 171.914 byte gzip dengan Node 24.22.1. Chromium memakai bundle tersebut dan perangkat simulasi di localhost untuk memeriksa urutan HTTPS → LoRa → HTTPS, keberhasilan terbaru pada kedua jalur, keadaan tanpa jalur, serta panel dwibahasa pada lebar 320 sampai 1.440 px.

Build `heltec_v3` tanpa credential lokal lulus. PlatformIO melaporkan 133.276 byte RAM statis dan 2.115.953 byte flash. ELF memuat `__wrap_mbedtls_ssl_setup`. Firmware belum dipasang ke perangkat.

Alih jalur dan deduplikasi website masih perlu diuji dengan stasiun serta gateway yang telah diprovisi. Urutan pengujiannya adalah pengiriman HTTPS langsung, gangguan Wi-Fi atau website, pengiriman lewat gateway ke kartu yang sama, lalu pemulihan pengiriman langsung. Bitmap gateway hanya membuktikan penerimaan di gateway.

## 2026-12-15 · Build bench self-stress

`self_http_stress.h` (identik di kedua repo) menjalankan skenario STALL, BURST, FLOOD, SLOW, ABORT dan SQUEEZE ke web server board sendiri lewat loopback lwIP, dan mencetak `[Stress] ...` tiap 30 s. Aktifkan dengan `PLATFORMIO_BUILD_FLAGS="-D STATION_STRESS=1" pio run -t upload`; jangan dipasang di instalasi.

Temuan: start discovery Meter Lab memicu panic `Stack canary watchpoint triggered (meter-acquisiti)`. Diukur dengan `-fstack-usage`, rantai acquisition 5120 + processCommands 3440 + processMeterLab 2864 + MeterDiscovery::begin 3184 byte melebihi stack 12.288 byte. MeterDiscovery kini di-reset di tempat dan buffer command dibuat static: rantai menjadi 10.304 byte. Baris `[Stack]` melaporkan margin stack minimum tiap menit.

## 2026-12-15 · Task watchdog saat streaming /api/status

Riwayat boot Client bench mencatat reset `task_wdt`, `int_wdt` dan `panic`. Core dump yang tersimpan (task watchdog, loopTask di CPU 0), dibaca dari partisi `coredump` dan disimbolkan dengan build lokal dari commit yang sama, menunjukkan loopTask di `/api/status` tertahan di `NetworkClient::write` -> `select()`: `WebServer::sendContent` milik Arduino menulis penutup chunk secara blocking. `BoundedWebServer::sendChunk` kini mengirim setiap byte respons chunked lewat penulis berbatas 5 s. `./tools/test.ps1` dan build firmware lulus; capture bench 10 menit tanpa reset. Dump `int_wdt` dan `panic` sudah tertimpa sebelum dianalisis: NOT DIAGNOSED.

## 2026-12-15 · Heartbeat status stasiun

Bench hardware, dua Heltec V3.4 berjarak beberapa meter, US_FCC_15_249 di 915.000 MHz: sebelum perubahan Client menerima semua Beacon terautentikasi tetapi tidak mengirim apa pun; setelahnya Gateway menerima record status (`V3_DATA_RX`, -27 dBm, SNR 12 dB, `app_ack=1`). `./tools/test.ps1` dan build firmware lulus. Meter Modbus asli, profil duty ID_920_923 dan operasi multi-Client NOT MEASURED pada sesi ini.

## 2026-12-14 · Checkpoint tunggu airtime dan waiver operator

`airtime_ledger.h` bersama (identik byte dengan Gateway) menyimpan sisa tunggu duty setiap menit dan menyediakan waiver operator sebelum frame pertama setelah boot. Uji native ledger (termasuk 10.000 urutan pemadaman acak dengan checkpoint tunggu, terburuk 16,97 s dari 36 s), `./tools/test.ps1`, uji browser Adaptive-LoRa, self-test vendor dan build FRESHNESS lulus. Lanjutan tunggu dan waiver di board NOT MEASURED.

## 2026-12-14 · Band board 863-928 MHz

Profil board vendor menerima 863-928 MHz untuk `EU_868_SRD` (keputusan pemilik, patch lokal tercatat dan identik dengan Gateway). `python tools/check_adaptive_lora.py --self-test`, `./tools/test.ps1` dan build FRESHNESS dijalankan untuk perubahan ini. Performa RF di 868 MHz NOT MEASURED.

## 2026-12-14 · Riwayat airtime Adaptive-LoRa di flash

[Catatan eksperimen](../engineering/LORA_EXPERIMENTAL_V0_1_0.md#persistent-airtime-history) menjelaskan penyimpanan jatah airtime, pemulihan setelah listrik padam, dan diagnostik saat boot. Boot pertama pada profil `ID_920_923` tanpa riwayat yang dapat dipakai tetap menunggu sekitar 61 menit. Pengujian native stasiun, pemeriksaan dokumentasi, dan pengujian mandiri file vendor Adaptive-LoRa lulus. Riwayat airtime bersama lulus 10.000 rangkaian uji acak dengan simulasi padam listrik. Waktu pemulihan, perilaku NVS saat tegangan turun, airtime, dan heap pada board belum diukur.

## 2026-12-14 · Pairing gateway dan diagnostik trial

Worker Adaptive kini mencetak pemberitahuan tunggu duty saat boot dan baris `[Adaptive] heap free/largest/min/stack_hw` setiap 30 detik; tidak ada byte protokol, codec, file vendor atau web yang berubah. `./tools/test.ps1` dan `python tools/check_docs.py` lulus. Build `heltec_v3` FRESHNESS lulus dengan RAM statis 131.476 byte dan flash 2.107.897 byte. Suite lintas repositori milik repositori Gateway lulus dengan encoder, sender, parser kredensial dan gerbang profil branch ini, termasuk kredensial hasil `secure_provision.py` upstream untuk profil bench dan `ID_920_923` (transmisi pertama sekitar 3.660 detik setelah boot karena beban duty). Sweep seed 228 dinyatakan sebagai asersi khusus ROTATION ([rincian](../engineering/LORA_EXPERIMENTAL_V0_1_0.md#gateway-pairing-and-seed-228-resolution-14-december-2026)). Heap bebas dan RF fisik tetap NOT MEASURED.

## 2026-12-14 · Audit lanjutan client LoRa

Build lokal heltec_v3 FRESHNESS lulus dengan RAM statis 131.476 byte, flash 2.106.921 byte dan wrapper TLS terverifikasi. Saat Adaptive dipilih, stack wire v1 sebesar 8.192 byte tidak dialokasikan. Pengujian native stasiun, enam kasus integrasi untuk kedua preset dan pengujian dasbor Adaptive dua bahasa lulus. Pengujian mencakup pergantian sampel sebelum Request, penolakan pergantian setelah Request, ACK lama dan penghapusan credential setelah restart. Heap aktual, RF, watchdog dan HTTPS bersamaan dengan radio belum diukur. Kegagalan historis pengujian rotasi upstream masih terbuka.

## 2026-12-14 · Eksperimen client Adaptive-LoRa

[Catatan eksperimen](../engineering/LORA_EXPERIMENTAL_V0_1_0.md) membahas client jadwal 4 pada cabang terpisah. Build Heltec awal, ROTATION dan FRESHNESS lulus. Pengujian native stasiun, dasbor hasil build, kontrak gas situs dan enam pengujian integrasi stasiun lulus. Sebanyak 460 pengujian bawaan upstream lulus. Saat FRESHNESS dipaksakan untuk seluruh pengujian upstream, satu pemeriksaan rotasi gagal karena ada 129 pengiriman sementara harapannya 128. RAM statis bertambah 168 byte dan objek Runtime opsional bertambah 9.824 byte. RF fisik, heap, operasi bersamaan dengan TLS dan margin watchdog belum diukur. Tidak ada stasiun yang di-flash.

## Simpan-lalu-kirim tren gas untuk 4.2.0-rc.12

`./tools/test.ps1` lulus, termasuk executable baru `test_gas_trend_store`. Pengujian ini mencakup putaran ring melewati 4.032 slot dengan 288 record hari terlama yang belum dikonfirmasi dihitung sebagai dibuang, penolakan penulisan setelah jam mundur, penolakan CRC untuk setiap perubahan satu byte dalam record, listrik padam setelah 10 dari 32 byte capture dan setelah 31 byte record pelepasan (record terpotong diabaikan setelah reboot dan penambahan berikutnya mengisi sampai batas record), pelepasan hanya setelah konfirmasi, pelepasan pada tanda terima duplikat (HTTP 200 dengan `event_id` yang sama), batas 14 hari satu detik sebelum dan sesudahnya serta penghapusan hari yang capture terakhirnya sudah berumur 14 hari, header rusak yang dikarantina, dan file milik binding lain. `test_iot_contract` memeriksa jendela capture pada 0, 120, dan 121 detik serta **Read now** dengan selisih jam perangkat −30, −2, 0, dan +2 detik terhadap jam website. `python tools/test_iot_status_schema.py` memverifikasi empat kolom status baru.

Dengan `IOT_WEB_CONTRACT_PATH` mengarah ke checkout website 0.12.3-alpha, `node tools/test-iot-gas-contract.cjs` lulus. Isi tren yang dibangun ulang dari record ring tersimpan diterima validator website pada 0 dan 120 detik serta 13 hari kemudian, capture 121 detik ditolak di kedua sisi, dan handler ingest website yang sebenarnya dengan database tiruan mengembalikan tanda terima baru (201) dan duplikat (200) yang dilepas firmware, `EVENT_CONFLICT` dan `TREND_EXPIRED` (409) yang dilepas sebagai ditolak, serta `IOT_GAS_TREND_NOT_READY` (503) dan pembatasan laju (429) yang mempertahankan record.

Anggaran LittleFS berikut dihitung oleh uji native dari konstanta firmware sendiri. Partisi `spiffs` berukuran 0x1e0000 byte, yaitu 480 blok berukuran 4.096 byte. File hingga 512 byte disimpan inline di metadata direktori; setiap entri direktori dianggarkan 64 byte dan setiap pasangan metadata (dua blok) 1.024 byte entri, nilai minimum setelah pemisahan.

| Isi | Batas | Blok | Byte |
| --- | --- | ---: | ---: |
| CSV listrik `/d<hari>.csv` | 31 hari × 1.080 B | 31 | 126.976 |
| Capture listrik `/c<hari>.bin` | 31 hari × 446 B, inline | 0 | 0 |
| Gas per jam `/gh<n>.bin` | 62 hari × 778 B | 62 | 253.952 |
| Kursor ACK (HTTPS listrik dan gas, Adaptive-LoRa) | 8 × 20 B, inline | 0 | 0 |
| Salinan staging (`pending.csv`, `capture.pending`, `gas-hour.pending`) | 3 × 1 blok | 3 | 12.288 |
| Salinan staging yang dikarantina `.bad` sampai `.bad9` (hanya setelah kerusakan) | 18 × 1 blok | 18 | 73.728 |
| Metadata direktori | 23.778 B dalam 24 pasangan | 48 | 196.608 |
| Pasangan superblock dan cadangan copy-on-write | 2 + 4 | 6 | 24.576 |
| **Kasus terburuk yang sudah ada** | | **168** | **688.128 (35,0%)** |
| Ring tren gas `/gt<n>.bin` (baru) | 14 hari × 19.216 B (masing-masing 5 blok) | 70 | 286.720 |
| Karantina tren `/gt.bad` (baru, hanya setelah kerusakan) | 1 × 19.216 B | 5 | 20.480 |
| Tambahan metadata direktori (baru) | 25 pasangan, bukan 24 | 2 | 8.192 |
| **Kasus terburuk dengan ring** | | **245** | **1.003.520 (51,0%)** |
| **Kosong** | | **235** | **962.560 (49,0%)** |

Syarat ruang kosong 25% terpenuhi dengan 14 hari, sehingga ring tetap menampung 4.032 slot. Satu record tren berukuran 32 byte dan satu file hari paling besar 19.216 byte. Pengaturan, catatan crash, core dump, dan aset web tidak berada di LittleFS (NVS, partisi `coredump`, dan image aplikasi). Arsip listrik dihapus tepat satu hari pada setiap pergantian hari, sehingga stasiun listrik yang mati lebih dari sehari dapat menyimpan file listrik lama melewati 31 hari; mode Gas tidak menulis file listrik.

RAM: ring tidak menyimpan antrean di memori. Ring membaca potongan 256 byte pada stack task pengunggah dan hanya menyimpan titik terbaru (32 byte sampel dan waktu) di RAM. Objek statis baru dalam ELF adalah `ring` (24 byte), `filesystem` (4), `adapter` (1), dan `ready` (1); tidak ada yang melebihi 1 KiB. `pio run -d firmware -e heltec_v3` tanpa provisi lulus dengan RAM statis 131.508 byte (40,1%) dan flash aplikasi 2.087.805 byte (66,4%), dibandingkan 131.468 dan 2.087.573 byte untuk `bc40d98`; pada build ini worker pengunggah tidak ikut dikompilasi. Untuk mengukur pengunggah itu sendiri, build yang sama diulang dengan header sintetis dari generator website (kunci tiruan, endpoint `synthetic.invalid`, tidak pernah di-flash): RAM statis 133.612 byte dan flash 2.167.681 byte, dibandingkan 133.564 dan 2.160.901 byte untuk source pengunggah `bc40d98`, jadi bertambah 48 byte RAM statis dan 6.780 byte flash. ELF berisi `__wrap_mbedtls_ssl_setup`. Heap saat berjalan dan batas tertinggi stack task pengunggah belum diukur; keduanya memerlukan stasiun yang sudah diprovisi.

Buffer TLS, pengaturan Wi-Fi, pin, LoRa, OLED, dan penanganan koneksi HTTP tidak berubah. Pemakaian ulang satu koneksi TLS (HTTP keep-alive) memerlukan pengukuran heap di stasiun lebih dulu dan menjadi tindak lanjut. Validasi perangkat keras untuk ring, termasuk pemutusan Wi-Fi minimal 20 menit lalu pengunggahan antrean, masih tertunda.

## Konsolidasi repositori pada 5 Desember 2026

Manual, referensi teknis, dan halaman awal kini tersedia dalam dua bahasa dengan tautan ke topik yang sama. Lima puluh dua panduan lama dan empat file sumber atau alat yang tidak terpakai dihapus. Generator menghasilkan kembali 48 SVG yang diperiksa alat dokumentasi. Tautan relatif dan gambar diperiksa hingga kapitalisasi nama file.

Pengujian native Windows, pemeriksaan dokumen, audit keamanan untuk file terlacak, verifikasi provenance Adaptive-LoRa, dan pemeriksaan skema status IoT lulus. Build dan pemeriksaan web dengan Node 24.22.1 menghasilkan 171.754 byte gzip, di bawah batas 168 KiB. Uji browser memakai bundle firmware dan API simulasi, serta merender 48 SVG. Pekerjaan ini tidak mencakup build firmware, perakitan paket rilis, atau uji perangkat fisik.

## Diagnostik live gas dan crash untuk 4.2.0-rc.11

Uji native Windows mencakup penghitungan keputusan pada sampel berulang serta prefiks ELF yang cocok, berbeda, dan tidak diketahui. Uji skema IoT memeriksa field status live, dan uji dashboard hasil build menampilkan dump dari build lain bersama data heap dari sesi sebelumnya. Verifikasi serial, lease penonton, dan hasil POST live memerlukan stasiun terprovisi dengan meter tersambung dan tampilan live website terbuka.

## Log diagnostik bersama untuk 4.2.0-rc.10

Build terprovisi `pio run -d firmware -e heltec_v3` lulus dengan RAM statis 133.452 byte, dibandingkan 141.804 byte untuk build yang sama dari 4.2.0-rc.9. Pada image hasil link, `diagnosticView` turun dari 8.352 menjadi 160 byte, yang juga menjadi ukuran item antrean, dan `diagnosticLogView` menambah satu log bersama 8.193 byte. Uji perangkat keras untuk `/api/diagnostic` dan angka heap di `/api/status` masih tertunda.

## Wiring Rev.5 untuk 4.2.0-rc.9

Pada 4 Desember 2026 uji pin dijalankan pada Heltec V3.4 stasiun hanya dengan kabel jumper. GPIO47 yang dibuat HIGH dan LOW tidak pernah terbaca di GPIO48, dan frame UART 8 byte pada 9600 baud kembali nol byte di setiap putaran. GPIO4 ke GPIO5, GPIO41 ke GPIO42, GPIO42 ke GPIO41, GPIO7 ke GPIO40 dan GPIO40 ke GPIO7 lulus uji level dan perbandingan frame UART. Dengan scanner, jalur Rev.3 yang disolder tidak mengembalikan satu byte pun untuk 1.198 query FC03 dan FC04 pada delapan baud dan empat format frame, sedangkan flow meter yang sama menjawab lewat RS485 pada GPIO biasa. Firmware Rev.5 dibangun tanpa build ulang SDK. Uji perangkat keras pada board Rev.5 yang disolder masih tertunda.

## Tren gas lima menitan untuk 4.2.0-rc.8

`./tools/test.ps1` lulus seluruh pengujian native, termasuk kecocokan byte JSON tren, batas slot, metrik yang hilang, kapasitas payload, dan klasifikasi percobaan ulang. `python tools/test_iot_status_schema.py` memverifikasi tiga field status baru. `python tools/security_audit.py --current` lulus. `node tools/test-iot-gas-contract.cjs` memeriksa isi tren firmware terhadap validator pada checkout API tren gas lokal dan menguji konfirmasi heartbeat serta live dengan database tiruan.

Dengan Node 24.22.1, `npm ci` dan `npm run build:web` lulus. Payload gzip tetap 171.555 byte. `python tools/check_docs.py` lulus pemeriksaan versi, dokumentasi, dan aset.

`pio run` untuk Heltec tanpa provisi memakai cache SDK terverifikasi. Build menggunakan RAM statis 139.708 byte (42,6%) dan flash aplikasi 2.093.265 byte (66,5%). ELF memuat `__wrap_mbedtls_ssl_setup`. Angka ini berasal dari build yang memakai alur request HTTP bawaan dan memeriksa tenggat gas sebelum memulai HTTPS.

`python tools/package.py` memverifikasi ZIP rilis, layout partisi, dan hash manifest. Pengujian perangkat keras masih tertunda.

## Heap HTTPS untuk 4.2.0-rc.7

Pada 3 Desember 2026, stasiun lapangan dengan rc.6 dalam mode Gas terhubung ke Wi-Fi dengan RSSI −51 dBm dan memiliki sampel jam RTC valid berumur 220 ms. `/api/status` melaporkan 11 percobaan heartbeat, nol diterima dan 11 gagal, dengan `heartbeat_tls_out_of_memory`, galat TLS 32512 (`MBEDTLS_ERR_SSL_ALLOC_FAILED`), dan galat transport 28674 (`ESP_ERR_HTTP_CONNECT`). Sebelum pengiriman, heap internal bebas 46.604 byte dan blok terbesar 31.732 byte. Stasiun tidak memiliki PSRAM. Perbaikan buffer TLS asimetris masih menunggu verifikasi pada perangkat keras.

`./tools/test.ps1` lulus untuk 13 program uji native dan empat pemeriksaan pendamping. `python tools/test_iot_status_schema.py` lulus untuk 55 field dan field kondisional. `python tools/check_iot_provision.py --self-test` lulus. `python tools/security_audit.py --current` lulus setelah memindai 397 file dan mengekstrak empat aliran teks PDF.

`python tools/check_docs.py` lulus setelah build ulang memperbarui versi bundle dan hash metadata npm. Payload gzip tetap 171.555 byte dalam batas 168 KiB. Build `pio run` tanpa provisi lulus dengan RAM statis 145.340 byte (44,4%) dan flash aplikasi 2.103.161 byte (66,9%). `python tools/package.py` memverifikasi ZIP rilis berisi 405 file, termasuk tata letak partisi, CRC ZIP, dan hash manifest. Pengujian perangkat keras masih tertunda.

Setelah perubahan TLS, `pio run` membangun ulang SDK dan aplikasi. Konfigurasi SDK yang dihasilkan dan header SDK yang dipakai saat kompilasi sama-sama mengaktifkan rekaman TLS asimetris dengan 16.384 byte untuk data masuk dan 4.096 byte untuk data keluar. Aplikasi tanpa provisi memakai RAM statis 145.340 byte (44,4%) dan flash 2.103.137 byte (66,9%), berkurang 24 byte flash dari build diagnosis jam gas.

Build asimetris yang sudah diprovisi di-flash ke stasiun lapangan. Handshake kemudian gagal lebih lambat, saat verifikasi sertifikat: serial menampilkan `esp-x509-crt-bundle: PK verify failed with error 0x10` (`MBEDTLS_ERR_MPI_ALLOC_FAILED`), galat TLS 0x3000, dan heap bebas minimum 64 byte, juga tanpa klien dashboard. Rekaman sertifikat TLS 1.2 website terukur 3.978 byte. Build berikutnya menambahkan `CONFIG_MBEDTLS_SSL_PROTO_DTLS=n` dan `CONFIG_MBEDTLS_DYNAMIC_BUFFER=y`. Header SDK hasil kompilasi memastikan `CONFIG_MBEDTLS_DYNAMIC_BUFFER 1` tanpa DTLS. Berbagi snapshot core 0 menurunkan RAM statis build terprovisi dari 147.436 menjadi 141.804 byte. Pada boot pertama, log serial masih menampilkan kegagalan alokasi di dalam operasi RSA (`0x4290`) dengan heap minimum 596 byte, sehingga keberhasilannya belum konsisten. Pemilik kemudian memastikan stasiun tersambung ke website dengan build ini. Arduino 3.3.11 mengganti jumlah buffer RX Wi-Fi dinamis dari SDK menjadi 32 saat runtime, dan ini dugaan tersisa untuk heap yang terpakai selama handshake. Perbaikan lanjutan membatasi jumlah buffer ini dan masih perlu diuji pada perangkat.

Tinjauan independen terhadap ELF lapangan kemudian tidak menemukan simbol `__wrap_mbedtls_ssl_*` maupun opsi `--wrap` di `ld_flags` Arduino, padahal `libmbedtls_2.a` mendefinisikan kedua belas wrapper tersebut. Build yang di-flash karena itu masih memakai buffer TLS tetap. `tools/pio_tls_wrap.py` menambahkan dua belas opsi `--wrap` yang sama dengan CMakeLists mbedTLS milik ESP-IDF saat header SDK hasil kompilasi mengaktifkan buffer dinamis. Diagnosis `waiting_for_gas_clock` dari kandidat ini ditarik karena dapat menggantikan status percobaan ulang dan mereset `lastHttp`. Image hasil build ulang dengan wrapper yang ter-link belum di-flash dan diukur.

## Pemulihan dashboard dan penyimpanan lokal untuk 4.2.0-rc.2

Uji native Windows lulus untuk frame gas lapangan, profil listrik, transport ModbusMaster, penyimpanan dan pengiriman LoRa, serta request HTTP yang datang terpotong. Server memberi waktu lima detik untuk menerima request sambil tetap memberi giliran ke scheduler. Parser Arduino membaca request yang telah diterima lengkap. Perubahan ini menutup jalur yang bisa membuat core UI tertahan sampai watchdog aktif.

Node 24.22.1 menghasilkan ulang bundle gzip 168.913 byte dalam batas 168 KiB. Regresi browser lulus untuk tampilan dan putar ulang RS485, mode listrik dan gas, pencarian meter, Wi-Fi Enterprise, dan kedua protokol LoRa. Uji penyimpanan memakai dashboard hasil build dan halaman recovery di firmware dengan perangkat simulasi. Uji mencakup percobaan muat ulang yang gagal, konfirmasi ketik, pemeriksaan hasil format, dan restart terpisah. Pemeriksaan kontrak gas memakai checkout website lokal, kredensial sintetis, dan penyimpanan simulasi.

Build rilis Heltec memakai 168.108 byte RAM statis (51,3%) dan 2.081.989 byte flash aplikasi (66,2% dari slot 3 MiB). Build lokal terpisah dengan provisi HTTPS memakai 170.204 byte RAM statis dan 2.151.681 byte flash aplikasi. Sketch mandiri FortSerialDebug berhasil dikompilasi.

Validasi menggunakan pengujian komputer dan hasil kompilasi. Pengujian fisik perlu mencakup koneksi ke AP sebelum dan sesudah dashboard dibuka, alasan reset melalui USB Serial 115200 baud, serta startup radio dan pertukaran RF pada masing-masing protokol. Log reset dari stasiun terdampak diperlukan untuk memastikan penyebabnya di lapangan.

## Kandidat flow meter 4.1.0-rc.1

Jalur ModbusMaster memutar ulang 14 respons meter turbin gas dan menghasilkan debit standar serta volume total yang sesuai dengan nilai referensi. Uji native mencakup isi heartbeat, telemetri, dan checkpoint listrik yang identik dengan hasil terdahulu, field gas yang terpisah, waktu dan celah catatan per jam, CRC arsip serta catatan tetap, rollover dan penurunan totalizer, histeresis serta debounce alarm, dan pemulihan pengaturan versi 1 serta pembacaan ulang versi 2.

Chromium menguji gzip firmware melalui API simulasi. Uji mencakup penyimpanan pengaturan serial dan alarm, gauge langsung, sampel nol, hilang, dan kedaluwarsa, grafik WIB 24/48 jam dengan celah, indikator alarm, pesan profil situs yang tidak sesuai, kembali ke checkpoint listrik, bahasa Inggris dan Indonesia, reduced motion, serta tampilan ponsel. Bundle gzip memakai 162.538 dari batas 163.840 byte.

Uji kontrak situs mengompilasi header sintetis keluaran situs tanpa modifikasi. Validator situs menerima isi heartbeat, catatan per jam, dan pembacaan live dari firmware serta menolak data campuran dan catatan yang terlambat. Parser firmware menerima respons saat kartu dilihat atau tidak dilihat dari handler situs dengan database simulasi, dan menolak respons pembatasan laju sebagai konfirmasi.

Peta meter sudah diidentifikasi pada reader terpisah dan dibandingkan dengan tampilan meter. Firmware gabungan Rev.3, waktu per jam DS3231 pada board, pengiriman dan tampilan live melalui HTTPS situs, keluaran alarm lokal, dan rollover fisik totalizer masih perlu diuji di lapangan. Board dan bus meter tidak disentuh selama uji software ini. [Panduan flow meter](MANUAL.md#gas-flow-operation)

## Audit software 1 Desember 2026

| Pemeriksaan | Bukti |
| --- | --- |
| Wiring dan alokasi pin | Gambar Rev.3 sesuai dengan UART1 GPIO47/48, arah GPIO4, DS3231 GPIO6/7, dan PWM GPIO5. Skematik Heltec V3.2 menjadi referensi jalur bawaan target V3.4 sesuai konfirmasi pemilik. Netlist memeriksa konflik pin internal dan eksternal. |
| Firmware dan diagnostik | Keduanya berhasil dikompilasi memakai pioarduino 55.03.311, Arduino ESP32 3.3.11, dan ESP-IDF 5.5.5. Firmware utama memakai 1.908.785 dari 3.145.728 byte slot aplikasi dan 156.940 dari 327.680 byte RAM statis menurut PlatformIO. Sketch memakai 336.051 byte flash aplikasi dan 35.064 byte RAM statis. SDK terkompilasi memakai flash 8 MB, tanpa PSRAM, TLS internal, dan pengecekan tanggal sertifikat. |
| Tes native | Lulus untuk frame dan kesalahan ModbusMaster FC03, resep pada INO yang sebenarnya, waktu checkpoint, simulasi putus saat penyimpanan, pemulihan setting, adapter station/PEAP, serta aturan alamat, sesi, ACK, dan batas 863 sampai 928 MHz. Vektor HMAC Energy Station v1 lulus. |
| Dashboard dan diagram | Microsoft Edge menguji aset gzip yang ditanam ke firmware dengan API lokal tiruan, termasuk EN/ID, trace, pemulihan AP/client/dual, state dan kunci LoRa, serta kontrol pairing. Sebanyak 34 SVG dirender. Payload gzip 163.717 byte dari batas 163.840 byte. |
| Paket rilis | Tool memeriksa tabel partisi flash 8 MB beserta MD5, pemilihan app0, offset dan isi binary gabungan, integritas ZIP, serta SHA-256 setiap file. Image publik dibangun dari source bersih tanpa header IoT lokal. |

Angka PlatformIO menunjukkan alokasi statis. Catat heap bebas minimum, blok berurutan terbesar, dan margin stack saat PEAP, LoRa, dan browser berjalan bersama di Heltec.

## Penerimaan hardware

Prosedur awal `4.0.0-rc.1` memakai wiring Rev.3 dan mengharapkan `heltec-v3.4` pada log USB. Prosedur itu membandingkan sampel CRC-valid dengan total meter, memeriksa apakah DS3231 tetap berjalan setelah power cycle, dan memeriksa apakah checkpoint tersimpan pada hari WIB yang tepat. Pengujian kegagalan mount dan pemulihan dilakukan secara terpisah.

Uji AP, station, dual, dan kehilangan router. Dengan akun uji IT, periksa PEAP, pemulihan lease, penolakan tanggal/sertifikat, serta kapasitas heap internal. Uji LoRa saat dashboard terbuka. Bukti awal link mencakup ACK HELLO terautentikasi, sampel yang cocok, dan permintaan checkpoint. Ukur retry dan paket hilang sebelum memperluas pemasangan. Catu, timing UART, OLED, buzzer, RF, dan Enterprise aktif tetap perlu diuji di lapangan.

## Crash dashboard, bus RTC dan storage kosong untuk 4.2.0-rc.3

Log Serial dari pemilik menunjukkan `abort()` di core 0. Backtrace yang didekode terhadap ELF lokal yang cocok (`6445df2bc`) berjalan dari `operator new` di `WebServer::sendHeader` melalui `WebServer::send` pada handler `/api/status`: heap habis saat handler memegang dokumen JSON penuh beserta salinan `String` penuh. Respons besar kini dialirkan dari dokumen dengan `measureJson()` dan penulis 512 byte, checkpoint status dibangun di tempat, route besar yang dipolling menolak dengan `503 low_memory` jika blok bersambung di bawah 12 KiB, dan server membuang request di bawah blok 4 KiB sebelum WebServer mengalokasikan argumennya. Log yang sama memperlihatkan banjir I2C `ESP_ERR_INVALID_STATE` dari pembacaan DS3231. Bus kini diinisialisasi ulang setelah tiga kegagalan dan diperiksa setiap lima detik. Partisi LittleFS yang terhapus total diinisialisasi saat boot.

`./tools/test.ps1` lulus dan `pio run` membangun `heltec_v3` dengan header HTTPS lokal pada 170.212 byte RAM statis. Ruang heap saat dashboard, HTTPS dan LoRa berjalan bersamaan, kabel RTC dan start radio masih perlu dikonfirmasi di stasiun.

## Forensik crash dan audit integrasi untuk 4.2.0-rc.4

Empat paket audit disiapkan dari basis rc.3. Commit storage, Wi-Fi dan flow/logging ditinjau baris demi baris lalu diintegrasikan. Dua perilaku pada commit flow/logging diperbaiki sebelum digabung: satu checkpoint yang tidak valid secara permanen dan konfirmasi gas yang lebih tua dari ring 62 hari masing-masing akan menghentikan pengiriman selamanya. Keduanya kini melaporkan kondisi tersebut lalu melanjutkan. Pembaca scan Wi-Fi tidak lagi memanggil server HTTP saat menyalin record driver. `WiFiScanClass::_scanDone()` milik core Arduino sudah diperiksa pada framework yang terpasang: fungsi tersebut langsung kembali kecuali `WIFI_SCANNING_BIT` aktif, sehingga daftar driver tetap tersedia bagi pembaca milik firmware.

Konfigurasi SDK bawaan framework sudah mengaktifkan core dump ELF ke flash dengan checksum CRC32, sehingga partisi dan flag build tidak perlu diubah. Kode baru membaca ringkasan yang tersimpan saat boot, mencatat riwayat alasan reset di core 1 dan menambahkan `/api/crash`, `/api/crash/download` dan `/api/crash/erase`.

`./tools/test.ps1` lulus, termasuk uji baru untuk riwayat boot dan probe storage. `pio run` membangun `heltec_v3` dengan 170.420 byte RAM statis dan 2.159.161 byte flash. Bundle web berukuran 169.704 byte gzip. `python tools/check_docs.py` lulus. Seluruh suite browser, `--storage-only` dan pemeriksaan baru `--crash-only` lulus terhadap mock localhost. Panic nyata, pengunduhan core dump melalui access point, riwayat boot setelah brownout dan ruang heap dengan beberapa ponsel terhubung masih perlu dikonfirmasi di stasiun.

## Deadlock RTC, penyimpanan dan memori pada stasiun lapangan untuk 4.2.0-rc.5

Pemeriksaan ini dijalankan pada Heltec V3.4 milik pemilik melalui USB pada 2 dan 3 Desember 2026.

Core dump yang tersimpan dari reset rc.4 didekode dengan GDB terhadap ELF yang cocok (`e7506e3031f9`). Thread `meter-acquisition` tertahan di `xQueueSemaphoreTake` yang dipanggil dari `TwoWire::end()` (`Wire.cpp:330`) di dalam `rtcRead()`. Ini memastikan deadlock yang dijelaskan di changelog.

Scanner I2C baca-saja sementara di-flash ke slot aplikasi lalu diganti kembali dengan firmware stasiun. SDA tetap tinggi saat pull-down internal aktif, jadi pull-up modul ada. SCL terbaca rendah saat pull-down aktif, jadi SCL tidak memiliki pull-up. Tidak ada alamat yang menjawab pada 100 kHz maupun 10 kHz. Sambungan SCL antara DS3231 dan GPIO7 terputus pada unit ini.

Region spiffs dibaca dengan `esptool read_flash`: 479 dari 480 sektor terhapus, termasuk blok 0 dan 1, dan satu sektor pada `0x5F000` berisi byte tanpa struktur. Salinan disimpan, region dihapus dengan `esptool erase_region`, lalu boot menginisialisasi dan me-mount LittleFS.

Build rc.5 kemudian di-flash. Stasiun boot dengan DS3231 masih terputus. Firmware mencetak satu baris `rtc_not_responding`, tidak ada error I2C lanjutan dan tidak ada reset watchdog selama menit-menit yang diamati. Memindahkan buffer sertifikat, pemulihan jam dan perintah yang jarang dipakai dari RAM statis ke alokasi heap singkat menurunkan RAM statis dari 170.420 menjadi 147.380 byte. Heap bebas saat idle naik dari 28.308 menjadi 51.452 byte dan blok bebas terbesar dari 18.420 menjadi 31.732 byte.

`./tools/test.ps1`, `python tools/check_docs.py`, `python tools/test_iot_status_schema.py`, serta suite browser `--storage-only`, `--crash-only` dan lengkap lulus. Belum dikonfirmasi di hardware: beberapa ponsel membuka dashboard bersamaan, unduhan core dump melalui access point, format dari dashboard pada partisi `no_superblock`, dan DS3231 setelah kabel SCL diperbaiki.

## Anggaran heap dashboard pada stasiun lapangan untuk 4.2.0-rc.6

Semua pengukuran dijalankan pada Heltec V3.4 milik pemilik dengan DS3231 terlepas (sambungan solder SCL putus) pada 3 Desember 2026. Sebuah komputer terhubung ke access point stasiun, sementara Serial direkam di COM8. Titik terendah heap setiap permintaan diukur dengan `heap_caps_monitor_local_minimum_free_size_start()` di sekitar handler.

**Mengapa dashboard tertahan di Connecting.** `/api/status` rc.5 berisi byte kontrol mentah pada `adaptiveLora.link.error` yang ditolak browser. ArduinoJson 7 menyimpan nilai `const char[N]` sebagai pointer, dan field tersebut berasal dari salinan lokal yang sudah tidak ada saat serialisasi. Ke-29 penugasan array char kini menyalin teksnya melalui `jsonText()`.

**Mengapa stasiun crash dengan dua ponsel.**
- Core dump yang didekode menunjukkan `operator new` gagal di `WebServer::sendHeader` di bawah `/api/status`.
- Pengukuran per permintaan pada rc.5 menunjukkan `/api/status` memakai 26 sampai 31 KB dari sekitar 44 KB yang bebas, dengan minimum sesekali 56 sampai 896 byte.
- Bagian terbesarnya adalah array `meterProfiles` 13,4 KB yang dibangun ulang pada setiap polling.
- Penulisan respons dalam potongan 512 byte juga membengkakkan memori segmen lwIP.

**Dua percobaan pra-rilis gagal di hardware dan sudah dihapus:**
- Task OLED terpisah memakan 13,6 KB heap.
- Batas pengiriman menunggu heap yang dipegang responsnya sendiri.

**Build final:**
- `/api/status` dialirkan dengan chunked transfer, dan `meterProfiles` dikirim satu profil demi satu profil.
- Respons ditulis dalam potongan 2 x MSS.
- `custom_sdkconfig` membatasi buffer RX Wi-Fi dinamis menjadi 12, menonaktifkan A-MPDU dan mengatur buffer kirim TCP ke 2872 byte. Nilai-nilai ini sudah diperiksa pada `sdkconfig.h` hasil kompilasi.

Hasil dengan build ini:
- Saat setiap endpoint diminta berurutan, tidak ada permintaan yang menurunkan heap bebas di bawah 16 KB.
- Uji banyak klien selama dua menit: tiga tab dashboard dalam konteks browser terpisah ditambah klien yang memanggil `/api/status` setiap detik.
  - 148 dari 148 balasan status ke tab berupa JSON valid, tanpa permintaan gagal dan tanpa sampel Connecting atau Connection lost.
  - Poller menerima 92 dari 92 balasan.
  - Stasiun tidak reset.
  - Heap bebas terendah 12.816 byte.

`./tools/test.ps1`, `python tools/check_docs.py`, `python tools/test_iot_status_schema.py` serta suite browser lengkap, `--storage-only` dan `--crash-only` lulus. Semua klien pada uji ini berbagi satu asosiasi Wi-Fi dari komputer penguji. Empat ponsel terpisah pada batas access point dan stasiun yang sekaligus menjalankan unggahan HTTPS belum diukur.
