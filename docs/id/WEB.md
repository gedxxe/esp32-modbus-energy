# Menggunakan dashboard lokal

[English](../WEB.md) · **Bahasa Indonesia**

Gunakan AP perangkat saat konfigurasi awal. Jika perangkat sudah terhubung ke Wi-Fi, gunakan IP client yang terlihat di halaman OLED **WI-FI / LORA**. Pilih **EN** atau **ID** di bagian atas. [Konfigurasi awal](../../README.id.md#3-menyalakan-pertama-kali)

| Halaman | Kegunaan |
| --- | --- |
| **Ringkasan** | Lihat angka dan riwayat. Mode listrik menampilkan energi kumulatif, arus jika didukung, serta daya atau faktor daya. Mode gas menampilkan dial, total, tekanan, suhu, dan konsumsi per jam. |
| **Koneksi meter** | Pilih mode dan setelan serial, scan alamat meter, atau buka diagnostik dan tangkapan mentah. |
| **Perangkat & arsip** | Periksa jam, Wi-Fi, OLED, LoRa, serta kondisi perangkat. Unduh arsip yang tersedia. |

Bagian atas menampilkan koneksi stasiun dan kondisi meter. Ringkasan menampilkan nilai register dan memutar ulang request serta respons RS485 saat datanya tiba. Tanda pisah menunjukkan angka belum tersedia.

## Mengambil angka meter terjadwal

Di **Checkpoint kWh terjadwal**, periksa tanggal WIB, pilih shift, lalu unduh CSV. Buka riwayat untuk memilih hari sebelumnya. Opsi selisih menambah kolom bila dua rekaman berurutan dapat dibandingkan. Jadwal pagi berjalan setiap setengah jam dari 06.00 sampai 08.00, dan jadwal sore dari 17.00 sampai 19.00. [Aturan waktu dan penyimpanan](CHECKPOINTS.md)

Pada mode gas, pilih **24 jam** atau **48 jam** di **Konsumsi per jam**. Batang nol adalah hasil yang sah. Celah berarti pasangan angka totalizer tidak dapat digunakan. [Catatan gas per jam](FLOW_METER.md#catatan-per-jam-dan-alarm)

## Membuka aplikasi dan memilih Wi-Fi

Di **Perangkat & arsip → Koneksi Wi-Fi**, pilih mode dan jaringan 2,4 GHz atau isi nama SSID persis di kolom manual. Untuk jaringan Personal, gunakan 8–63 karakter ASCII tercetak atau kunci WPA heksadesimal 64 digit. Kolom kosong memakai ulang kata sandi hanya untuk SSID yang sama. Pilih opsi jaringan terbuka jika diperlukan. Periksa **Hasil koneksi** setelah menyimpan.

| Mode | Alamat untuk membuka dashboard |
| --- | --- |
| Access point saja | Gunakan AP perangkat. Kredensial client tetap tersimpan. |
| Client dengan pemulihan AP | Gunakan AP saat percobaan koneksi, lalu alamat DHCP setelah masa tenggang AP 15 detik. |
| Access point + client | Gunakan salah satu antarmuka. Kanal AP mengikuti router. |

Firmware menunggu delapan detik setelah penyimpanan berhasil sebelum menerapkan mode. Setelan aktif tetap dipakai jika penyimpanan gagal. Jika koneksi client gagal atau terputus, AP pemulihan kembali tersedia. Jeda percobaan otomatis mulai dari sekitar 30 detik untuk jaringan Personal atau terbuka dan 60 detik untuk PEAP. Jeda bertambah saat kegagalan berulang hingga maksimal lima menit. Penolakan login PEAP atau perubahan sertifikat server dapat memerlukan tindakan operator. Dashboard menggunakan HTTP lokal dan token perubahan per boot. Gunakan LAN tepercaya yang mengizinkan akses antarklien.

AP mulai pada kanal 6 dan mendukung empat perangkat terhubung. Secara bawaan, setiap unit memiliki SSID berbeda dan memakai kata sandi penyiapan yang sama. Batasi akses fisik ke perangkat selama konfigurasi. Jika perangkat kelima gagal bergabung, putuskan salah satu dari empat perangkat lalu coba lagi. Dashboard yang sudah terhubung dapat menampilkan pembacaan lama sementara ketika perangkat merespons dengan HTTP 503 karena memori menipis. Dashboard akan meminta data kembali secara otomatis.

Pada mode gabungan, AP dan client berbagi satu radio. Saat client terhubung ke router, kanal AP dapat berpindah mengikuti kanal router. Jika ponsel gagal mengikuti perpindahan kanal, sambungkan kembali ke SSID perangkat dan buka dashboard di alamat AP pada OLED. Jika subnet router bertabrakan dengan subnet AP yang dikonfigurasi, periksa alamat AP terbaru pada OLED. Pada mode client atau gabungan, membuka **Perangkat & arsip** tanpa hasil pemindaian terbaru atau memilih **Pindai lagi** dapat mengganggu lalu lintas sesaat ketika radio memindai kanal lain. Gunakan halaman **Ringkasan** untuk pemantauan rutin.

AP menyediakan akses lokal. Jika ponsel memberi peringatan bahwa jaringan tidak memiliki internet, pilih untuk tetap terhubung (pada iPhone atau iPad, pilih **Without Internet** jika opsi itu muncul), lalu masukkan alamat AP yang ditampilkan langsung di browser. Perangkat tidak mencegat pemeriksaan konektivitas sistem operasi.

![Mode Wi-Fi dan pemulihan](../assets/network-modes.svg)

## Wi-Fi Enterprise

Pilih Enterprise untuk jaringan PEAP dan gunakan AP perangkat untuk menambah atau mengubah kredensial. Ikuti [panduan Wi-Fi Enterprise](ENTERPRISE_WIFI.md) untuk pengaturan kepercayaan server, autentikasi, dan DHCP.

## Memilih jaringan, IP khusus dan OLED

**Pindai lagi** memperbarui daftar jaringan. Pemindaian otomatis berjalan jika cache kosong atau lebih lama dari 30 detik, dengan paling banyak 16 jaringan terlihat. Masukkan SSID tersembunyi secara manual. Label hasil scan mengikuti informasi yang diumumkan jaringan. Gunakan mode keamanan dari IT.

Alamat AP khusus menerima alamat host IPv4 privat dengan subnet /24. Sambungkan ulang HP setelah menyimpannya. Jika subnet bertabrakan dengan router, firmware mencoba alamat cadangan. Panel menunjukkan alamat pilihan dan alamat AP aktif. Jika alamat lama gagal dibuka, lihat alamat aktif di [halaman jaringan OLED](OLED.md).

## Clock

Periksa waktu WIB sebelum mengandalkan pencatatan terjadwal. Browser menampilkan waktu dari acuan UTC perangkat dan memperbarui acuan setiap lima menit, saat revisi jam, atau saat tersambung kembali. **Sinkronkan RTC dari browser** harus dijalankan oleh operator. Gunakan browser dengan waktu yang benar dan hindari jendela pengambilan data. [Waktu checkpoint](CHECKPOINTS.md)

## Buzzer

Gunakan **Senyapkan alarm** di **Perangkat & arsip** untuk membisukan suara. Status alarm tetap terlihat di dashboard dan OLED. [Panduan OLED](OLED.md) menjelaskan cara memakai tombol USER.

## Menjalankan pipeline meter dari web

1. Di **Koneksi meter**, samakan model, alamat, dan format serial dengan meter. Gunakan **Arah manual** untuk rangkaian GPIO41 Rev.5. Mulai dari scan sempit pada ID yang diketahui. Probe Fort memakai FC03 di `0x0058` dengan dua word. Kandidat harus memberikan dua balasan data atau exception dengan CRC sah. Penerimaan angka energi diperiksa terpisah oleh profil yang dipilih. [Profil listrik](METER_PROFILES.md) · [Pencarian meter](METER_DISCOVERY.md)
2. Buka **Konsol diagnostik** untuk melihat setelan UART, respons, dan kesalahan. Untuk membaca register, masukkan alamat PDU heksadesimal dan satu sampai tiga word di **Baca register langsung**, lalu pilih **Baca word mentah**. Preset **Float primer** menyiapkan `primary` di **Input perintah** web. Pilih **Jalankan perintah** untuk membandingkan ABCD dan CDAB.
3. Jalankan perintah yang didukung melalui **Input perintah + Jalankan perintah** di web. Pemeriksaan `status`, `report`, dan `help` membiarkan pencatatan berjalan. Pembacaan mentah atau perubahan setelan uji memulai maintenance dan memutus kontinuitas interval. **Hentikan tes** menghentikan pekerjaan. **Lanjutkan pengukuran** memulihkan setelan dan pin produksi. Unduh hasil sebelum keluar dan salin **OUTPUT** ke chat bantuan jika perlu. [Daftar perintah dan resep lapangan](DIAGNOSTICS.md)

## Peta integrasi

| Fitur web | Jalur HTTP | Pemilik dan hasil |
| --- | --- | --- |
| Parameter node SX1262 dan kontrol pairing | `/api/lora/config`, `/api/lora/control` | Generasi setting core 1 terverifikasi, antrean radio core 0 terbatas |
| Protokol Adaptive-LoRa v7, unggah dan hapus credential | `/api/lora/stack`, `/api/lora/adaptive/credential`, `/api/lora/adaptive/credential/erase` | Input core 0 tervalidasi, penulisan NVS core 1 terverifikasi, protokol berlaku setelah reset |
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
| Ringkasan crash, unduh dan hapus core dump | `/api/crash`, `/api/crash/download`, `/api/crash/erase` | Ringkasan dan riwayat boot dapat dibaca dari kedua antarmuka. Unduh dan hapus memerlukan token sesi dan klien yang terhubung ke access point stasiun, karena dump berisi isi RAM. Lihat [diagnosis crash](CRASH_DIAGNOSIS.md). |

HTTP 202 menandai perintah masuk antrean. Tunggu hasil dengan ID yang sama untuk memastikan penyimpanan. Pemilik UART memeriksa kembali mode saat eksekusi. Hentikan dan Lanjutkan memakai jalur prioritas. Polling berhenti saat panel detail ditutup. Browser berbagi satu slot API sampai seluruh respons diterima, dengan batas aktif delapan detik.

## Memeriksa instalasi terpadu

Periksa versi firmware di footer. Cocokkan pembacaan yang diterima dengan meter fisik, uji Hentikan dan Lanjutkan saat terjadi timeout, lalu periksa ekspor dan mode Wi-Fi yang dipilih. Untuk mode client, uji pemulihan AP saat router terputus. Catat hasil lapangan terpisah dari uji perangkat lunak. [Hasil verifikasi](VALIDATION.md)

**Bunyi saat perangkat menyala** di panel yang sama mengatur melodi singkat pada boot berikutnya dan aktif secara bawaan. Alarm memakai dua nada yang berselang. Kontrol mute di dashboard dan tekan lama USER tetap dapat membisukan alarm.

### Progres scan dan pemulihan

Koneksi client yang sudah aktif tetap dipertahankan. Scanner mengizinkan tiga percobaan dengan jeda 750 ms, batas radio 12 detik, dan batas keseluruhan 20 detik. Radio memakai 100–200 ms per kanal dan kembali ke kanal utama selama 50 ms. Akuisisi tetap di core 1. Scanner menunggu 300 ms setelah antarmuka station diaktifkan dan menahan asosiasi yang belum selesai sampai scan berakhir.

| Hasil | Arti |
| --- | --- |
| `radio_start` | Driver menolak mulai. |
| `radio_failed` | Driver melaporkan kegagalan saat selesai. |
| `radio_timeout` | Waktu scan radio habis. |
| `radio_enable` | Antarmuka station gagal diaktifkan. |

Scan yang selesai bisa menghasilkan daftar kosong. Jika HTTP terputus, browser membaca ulang generasi scan yang sama dan mempertahankan daftar terakhir. Salin alasan serta kode driver ke chat bantuan. Dari **Arduino IDE Serial Monitor pada 115200 baud**, salin baris **OUTPUT** yang diawali `[WiFi scan]`.

### Membaca diagram komunikasi

Buka **Aktivitas RS485** untuk melihat UART1, transceiver, dan meter. TX bergerak ke meter. Frame RX yang tertangkap bergerak kembali, dengan warna jingga untuk frame yang gagal validasi. Timeout hanya menampilkan request. Label DE dan /RE menunjukkan arah terakhir yang tercatat dari perangkat lunak. Ring menyimpan 32 event dengan timestamp perangkat.

Browser membaca hingga delapan event per halaman setiap 500 ms. Permintaan dipercepat jika masih ada antrean dan diulang setelah 1,2 detik jika gagal. Gagal mengambil event menunjukkan masalah pada jalur browser ke perangkat. Gunakan tangkapan mentah untuk memeriksa bus.

Replay memperlambat satu transaksi menjadi sekitar 3,2 detik dan menunggu hingga selesai sebelum menampilkan transaksi tertunda terbaru. Selisih timestamp asli terlihat di bawah replay. Riwayat awal, celah urutan, dan balasan tanpa request tidak memulai replay. Pengaturan reduced motion menghentikan replay dan animasi angka.

## API discovery dan meter bernama

Adapter meter-lab menyediakan discovery serta registry flash yang sama dengan panel lokal melalui queue pemilik. Request baca tidak mengganggu pengukuran. Alur operator serta batasnya dijelaskan pada [Pencarian meter](METER_DISCOVERY.md).

| Route | Methods | Perilaku |
| --- | --- | --- |
| `/api/meter-lab` | GET, POST | GET mengembalikan bukti serta record bernama, dengan `download=1` untuk ekspor JSON. POST mengantrekan `start`, `save`, `select` atau `remove` beserta ID penyelesaian. |
| `/api/meter-lab/stop` | POST | Stop prioritas untuk run yang cocok melalui token atomik terpisah tanpa membatalkan POST yang sudah diterima. |


[Diagnostik referensi Habuer](HABUER.md) memakai konsol dan transport yang sama. Pilih profil sebelum membaca atau melakukan scan.

[Profil Acrel ACR/APM dan commissioning](ACREL_ACR_APM.md) menjelaskan ID tambahan, energi Float32, perbedaan manual serta alur verifikasi perangkat tersimpan.

ADL400 tetap satu pilihan model dengan preset pembandingan diagnostik tanpa pemilih sumber. [ADL400](ADL400_FIX.md).
