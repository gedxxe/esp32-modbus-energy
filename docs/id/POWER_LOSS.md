# Audit listrik terputus dan penyimpanan

[English](../POWER_LOSS.md) · **Bahasa Indonesia** · [Validasi](VALIDATION.md) · [Node LoRa](LORA.md)

Setelah listrik padam, periksa kondisi penyimpanan dan ekspor rekaman yang berhasil dipulihkan sebelum pemeliharaan. Saat boot, logger memeriksa CRC dan memulihkan salinan yang masih utuh. Pembacaan yang tertahan di RAM atau penulisan yang terputus bisa hilang. NVS dan LittleFS menyimpan salinan terpisah pada satu chip flash. Pemulihan memerlukan sedikitnya satu salinan utuh.

Data utama adalah sepuluh checkpoint kWh kumulatif harian dengan timestamp request/response, counter mentah, nilai engineering dan identitas meter/rasio. Capture tidak disimpulkan dari angka terakhir browser. Sembilan interval konsumsi lama tetap menjadi analisis terpisah.

![Penyimpanan dan pemulihan restart](../assets/power-recovery.svg)

## Pemulihan konfigurasi dan arsip

Konfigurasi meter/Wi-Fi memakai bank generation dengan readback dan status salinan bermasalah. Unit baru menunggu save meter terkonfirmasi. Staging lama tidak boleh menurunkan versi arsip atau mengganti checkpoint immutable yang bertentangan. Payload dalam dan schema capture tetap mengikuti kontrak existing. Lihat [kesiapan fleet](VALIDATION.md) untuk migrasi, downgrade dan batas instalasi pertama.


## Temuan yang diperbaiki pada 3.4.0

| Temuan | Risiko sebelumnya | Perbaikan |
| --- | --- | --- |
| Simpan NVS hanya memeriksa jumlah byte hasil tulis | Record disebut durable sebelum isinya diperiksa | Baca ulang panjang dan seluruh byte sebelum menandai terverifikasi |
| Staging valid dapat dibuka lagi dengan truncation | Gangguan berikutnya dapat merusak staging terbaru | Validasi dan promosikan staging sebelum namanya dipakai ulang |
| Promosi backup mempercayai berkas utama | Berkas utama rusak dapat menggantikan backup valid | Validasi salinan dan karantina record ditolak dalam nama `.bad` terbatas |
| Recovery memilih salinan valid pertama | Alternatif lebih baru dapat terlewat | Bandingkan tanggal, revision dan generation |
| Konfigurasi meter rusak dapat memakai default | Respons valid dari alamat yang ditebak dapat ditafsirkan dengan profil salah | Hentikan produksi sampai konfigurasi terverifikasi disimpan, dengan log/web/diagnostik tetap tersedia |
| Interval lama hanya diperiksa ukuran, magic dan CRC | NaN atau flag complete tidak konsisten belum ditolak | Validasi tanggal, angka, representasi boolean dan kualitas |
| Beberapa setting belum memakai baca ulang konsisten | Perubahan RAM dianggap tersimpan | Gunakan verifikasi tulis/baca ulang dan laporkan kegagalan |

Register, ID profil immutable, pembaca schema capture 1/2/3, CT/PT dan jadwal tidak diubah. Pengaturan LoRa memakai record dua bank tersendiri.

## Saat checkpoint disimpan

Core 1 menerima sampel setelah FC03 dan profil meter memvalidasinya. Request/response harus memenuhi jendela lima detik. Titik yang sudah ditangkap tidak ditimpa lagi pada hari tersebut.

Owner menyusun record schema 3 berukuran 446 byte beserta CRC16. Blob NVS ditulis lalu hasil baca ulang dibandingkan. Record juga ditulis ke `/capture.pending`, di-flush, diperiksa byte-nya, lalu dipromosikan ke `/c<day>.bin` menggunakan salinan yang telah divalidasi. Berkas utama hasil promosi divalidasi lagi sebelum backup dihapus. Bila validasi akhir gagal, backup tetap tersedia. Staging valid diselamatkan sebelum namanya dibuka ulang. Staging **rusak** di `/capture.pending` kini dipindahkan ke nama karantina `.bad` sampai `.bad9` yang masih tersedia sebelum percobaan tulis dengan truncation; ketika rename gagal atau semua nama penuh, penulisan gagal secara aman tanpa menghapus buktinya. Karantina yang sudah terisi dapat membuat promosi berhenti agar bukti tidak ditimpa. Salinan lain yang terverifikasi tetap dapat melindungi capture, sedangkan status storage terganggu sampai pemulihan berhasil.

Penyimpanan NVS interval lima menit kini memverifikasi isi record terlebih dahulu dan tidak menulis ulang byte yang identik; record berubah, rusak, tidak ada, atau gagal dibaca tetap menggunakan jalur tulis dan readback tervalidasi. CSV legacy juga membandingkan seluruh isi file dengan batas buffer, sedangkan file staging tersisa atau file yang korup tetap melewati proses promosi setelah verifikasi ulang. Kebijakan ini mengurangi penulisan flash yang tidak perlu tanpa mengubah jadwal capture utama.

Capture disebut durable ketika sedikitnya satu salinan saat ini lolos jalur penyimpanan. Status NVS, berkas dan sumber recovery boot ditampilkan terpisah. Hasil tulis/baca ulang tidak membuktikan suplai akan tetap sesuai spesifikasi setelahnya. Status ini merupakan verifikasi software, bukan jaminan hardware terhadap mati listrik.

## Restart dan gangguan beberapa hari

Firmware tidak memformat filesystem gagal secara otomatis. Prosedur fisik menahan tombol untuk menghapus arsip tetap merupakan tindakan recovery yang disengaja.

Recovery memeriksa NVS, berkas utama, backup dan staging yang selesai di-flush. Penemuan tanggal arsip berbeda ke-65, termasuk tanggal yang lebih baru daripada seluruh indeks, selalu menandai recovery tidak lengkap (tidak boleh diam-diam menggeser tanggal tertua). Pemindaian direktori dapat meninjau sampai 4.096 entri dan mengurutkan 64 hari arsip terbaru tanpa bergantung pada urutan direktori; jika batas terlampaui, terdapat lebih dari 64 hari produksi berbeda atau mutex/root gagal, status recovery tidak lengkap dan pergantian hari capture **serta penulisan arsip filesystem** diblokir tanpa menghapus salinan NVS. Record terpotong, CRC salah, energi non-finite, metadata invalid atau timestamp di luar jendela ditolak. Record valid terbaru dipulihkan dan kontinuitas diputus. Capture lengkap tetap disimpan, sedangkan jadwal terlewat tanpa capture menjadi missed. Angka terlambat tidak digunakan untuk mengisi pengukuran masa lalu.

Sebelum pergantian hari, hari saat ini harus masuk arsip atau slot NVS hari sebelumnya yang dilindungi. Saat filesystem gagal, satu hari sebelumnya dapat menunggu di sana. Jika kedua slot recovery terisi, rollover berikutnya diblokir agar hari lama tidak tertimpa. Gangguan penyimpanan berkepanjangan dapat menghentikan capture baru. Periksa backlog dan recovery sebelum meninggalkan ruang panel.

Interval lama yang pulih dalam status ACTIVE diinterupsi dan tidak dinyatakan lengkap. NVS interval disimpan saat perubahan kualitas dan periodik lima menit, sehingga analisis berjalan dapat tertinggal dari RAM. CSV merupakan ekspor dengan promosi backup, bukan record primer dengan CRC sendiri. CSV tetap dapat diperiksa tetapi tidak dipakai mengarang capture primer tepercaya.

## Power dip dan batas hardware

SDK yang dipin mengaktifkan brownout detector dan build utama menolak konfigurasi yang mematikannya. Log boot dan dashboard menampilkan alasan reset Espressif. Brownout merupakan klasifikasi reset, bukan rekaman tegangan terkalibrasi atau daftar semua gangguan suplai. Padam cepat dapat terlihat sebagai POWERON pada boot berikutnya. Baterai DS3231 menjaga jam, bukan menyalakan ESP32 atau menyelesaikan penulisan flash.

Board ini belum memiliki masukan power-fail atau energi cadangan dengan hold-up terjamin. Interrupt tidak dapat menyimpan setelah energi yang dibutuhkan habis. Perlindungan lebih kuat memerlukan suplai stabil dan supervisor/UPS hardware dengan hold-up yang diukur pada beban gabungan Wi-Fi/radio. Nilai kapasitor saja belum membuktikan hold-up cukup. Cabang SX1262 membutuhkan margin dan decoupling pada [panduan wiring](LORA.md).

Espressif mendokumentasikan [pemulihan NVS setelah kehilangan daya](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/api-reference/storage/nvs_flash.html), termasuk kemungkinan hilangnya key yang sedang ditulis. Hal ini tidak menghapus keausan flash, kerusakan elektris atau batas tegangan. Ekspor dan gateway yang benar-benar menyimpan record tervalidasi menambah pilihan recovery. ACK radio saja belum membuktikan commit database.

## Validasi dan uji perangkat

Suite native menguji semua posisi truncation pada bank LoRa 80 byte dan record primer 446 byte. Cakupannya termasuk hasil tulis yang mengaku sukses tetapi salah, korupsi baca ulang, generation, kegagalan validasi akhir yang tetap mempertahankan backup serta kegagalan antaroperasi promosi dengan salinan utama valid/rusak. Suite sebelumnya memeriksa korupsi byte, titik immutable, RTC invalid, reboot dan rollover terlindungi. Ini model fault-injection, bukan simulasi elektris flash fisik.

Untuk bench, ekspor data lama dan gunakan meter/counter referensi. Lakukan power cycle di luar/dalam jadwal, lalu putuskan suplai pada variasi jeda ketika menyimpan capture/setting. Bandingkan sumber recovery, flag terverifikasi, raw/source dan CSV. Hasil harus sama dengan salah satu versi lengkap atau tetap missing, tanpa NaN, nol buatan atau interval complete palsu. Ulangi dengan storage penuh/tidak dapat di-mount dan pastikan hari sebelumnya terlindungi. Untuk power dip, catat tegangan rail dan alasan reset pada pengujian suplai rendah yang terkendali.

Pengujian software tidak melakukan pemutusan daya fisik, endurance, transien regulator atau TX RF. [VALIDATION](VALIDATION.md) memuat hasil aktual dan pekerjaan hardware yang tersisa.

### Cursor ACK HTTPS dan perbaikan RTC mundur

Jika uplink HTTPS langsung aktif, perbaikan RTC menuju hari yang lebih awal hanya diizinkan ketika `iot.cursorVerified=true`: cursor ACK tersimpan sudah lulus validasi, atau kedua file ACK telah dipastikan tidak ada oleh pemindaian boot normal. `archiveReady=true` hanya menandakan filesystem berhasil di-mount, bukan bukti cursor ACK sehat. Bila ACK rusak atau gagal dibaca sementara, perbaikan diblokir dengan `rtc_recovery_ack_cursor_unverified` tanpa mengubah DS3231 maupun arsip. Sinkronisasi waktu biasa tidak terpengaruh; schema flash dan LoRa tidak berubah.

## Pemulihan penyimpanan dari dashboard

Jika LittleFS gagal dimuat, stasiun mengarahkan beranda ke `/storage-recovery` yang dapat dibuka tanpa OLED atau tombol. Kontrol yang sama ada di **Perangkat & arsip → Penyimpanan dan restart** pada `/dashboard`. Pilih **Muat ulang** dahulu. Jika berhasil, pilih **Restart perangkat** agar stasiun memuat filesystem dan menyelaraskan arsip dengan NVS sebelum melanjutkan pengiriman.

Jika percobaan gagal, periksa tabel partisi dan cadangkan arsip yang masih bisa dipulihkan sebelum memilih **Format** dan mengetik `FORMAT`. Format hanya tersedia setelah percobaan mount gagal. Jika format gagal, jalankan **Muat ulang** lagi sebelum meminta format berikutnya. Tunggu sampai format berhasil sebelum restart. Format menghapus riwayat listrik dan gas serta posisi pengiriman di LittleFS. Pengaturan, kredensial, dan checkpoint listrik terverifikasi yang disimpan di NVS tetap ada. Firmware memblokir pemeliharaan di sekitar jadwal perekaman meter aktif. Jika partisi hilang, periksa layout flash.

Jika reset terjadi saat LittleFS menulis metadata direktori akar selama format, partisi bisa gagal dimuat. Mulai 4.2.0-rc.5, tugas akuisisi berhenti dipantau task watchdog selama pemanggilan format dari dashboard dan langsung didaftarkan kembali setelahnya. Halaman menampilkan **Sedang memformat LittleFS…** dan menunda permintaan muat ulang dan format sampai operasi selesai.

Sebelum memformat volume yang gagal dimuat, pilih **Salin laporan penyimpanan** di halaman pemulihan atau kartu penyimpanan perangkat. Jika browser memblokir akses clipboard, pilih dan salin JSON yang tampil di bawah tombol. Tempelkan laporan itu ke chat dukungan bersama log boot serta nama sketch dan skema partisi terakhir yang di-flash. Petunjuk signature dapat membantu membedakan metadata LittleFS dari kemungkinan header aplikasi ESP. Laporan ini tidak menentukan byte mana yang bisa dipulihkan.

Partisi yang seluruhnya terbaca `0xFF`, yaitu kondisi setelah penghapusan seluruh chip sebelum flashing, tidak memiliki filesystem maupun data. Mulai 4.2.0-rc.3 firmware memeriksa seluruh partisi saat boot dan menginisialisasinya otomatis dalam kondisi itu. Log boot menampilkan `initialized_blank_partition`. Kegagalan mount lainnya tetap memakai prosedur terkonfirmasi di atas.

Pada tabel partisi Heltec yang sesuai, upload PlatformIO biasa menulis di bawah area LittleFS. Kegagalan mount setelah flashing dapat terjadi setelah penghapusan seluruh chip, upload filesystem, atau perubahan lokasi filesystem. Upload aplikasi biasa yang terputus tidak dapat menghapus sebagian area LittleFS yang terpisah. Penyebab kegagalan mount berulang yang dilaporkan belum dapat dikaitkan dengan upload tertentu tanpa log dan bukti dari flash perangkat. Ikuti [prosedur flash yang mempertahankan arsip](FLASHING.md).

Salah satu hipotesis yang perlu diperiksa adalah apakah sketch lain pernah di-flash dengan skema partisi yang berbeda. Pada skema 8 MB bawaan Arduino IDE, SPIFFS dimulai di `0x670000`, sedangkan stasiun mengharapkan LittleFS di `0x610000`. Pergantian skema dapat mengubah isi rentang flash yang diharapkan stasiun.

Kasus lapangan yang dibaca dari stasiun pada 2 Desember 2026 terlihat seperti ini: 479 dari 480 sektor terhapus, termasuk blok 0 dan 1, dan satu sektor pada offset `0x5F000` berisi byte tanpa struktur. Blok 0 dan 1 menyimpan pasangan superblock LittleFS, sehingga jika keduanya terhapus LittleFS tidak memiliki titik masuk dan tidak ada isi partisi yang dapat dijangkau. Mulai 4.2.0-rc.5 boot mengklasifikasikan kasus ini sebagai `no_superblock`, mencetak jumlah sektor liar dan menawarkan **Format** di dashboard dan halaman pemulihan tanpa percobaan ulang terlebih dahulu. Konfirmasi ketik `FORMAT` tetap wajib dan tidak ada yang diformat otomatis. Penyebab sektor liar tersebut belum diketahui, karena formatter LittleFS yang dipakai tidak menghapus seluruh partisi.

Ketika LittleFS tidak tersedia, firmware tetap dapat menyimpan checkpoint listrik ke NVS dalam batas pergantian hari di atas. Riwayat gas tidak bisa disimpan ke flash, dan catatan per jam yang tertunda di RAM hilang saat restart. Pengirim HTTPS yang sudah dikonfigurasi tetap dapat mengirim heartbeat terautentikasi selama terhubung, tetapi pengiriman arsip dijeda. Adaptive-LoRa menjeda pengiriman riwayat dan pembaruan posisi pengiriman, sementara kebijakan telemetri langsung yang dikonfigurasi tetap berlaku.

## Inisialisasi fisik

Untuk partisi kosong yang gagal dimuat, lakukan reset dengan USER terlepas. Tekan USER saat animasi mulai dan tahan sampai konfirmasi lima detik selesai. Lepaskan lebih awal untuk membatalkan. Format menghapus arsip LittleFS. Pengaturan NVS tersimpan terpisah.
