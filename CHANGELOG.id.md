# Riwayat rilis

[Bahasa Inggris](CHANGELOG.md) · **Bahasa Indonesia**

## 4.2.0-rc.15

Perubahan ini belum dijalankan di papan. Selebihnya sama dengan rc.14.

- Kirim rekaman gas per jam lewat LoRa juga ketika rekaman itu terlambat masuk ke file hariannya. Sebelumnya, file harian yang tidak dapat diganti namanya selama lebih dari enam jam melewati 00:00 UTC dapat menyerahkan jam terakhir hari lama ke arsip saat pemindaian LoRa sudah berada di hari berikutnya. Posisi kirim lalu melewati jam itu, dan rekamannya tidak pernah dikirim. Rekaman itu tetap berada di arsip.

## 4.2.0-rc.14

Diuji sebagian di papan uji tanpa meter pada 2026-12-23. Giliran LoRa, jam yang melewati pergantian jalur kirim, dan flash yang rusak belum diuji di papan. [Validasi](docs/id/VALIDATION.md#2026-12-23--client-420-rc14-di-papan-uji)

- Jalankan papan dengan kartu gas-turbine tanpa mode meter tersimpan dalam mode gas, dengan slave 1 dan 9600 baud. Sebelumnya papan mulai dalam mode daya dan tidak mengirim pembacaan. Pilihan ini tidak disimpan, sehingga penyimpanan pertama operator di Setup yang menentukan. Mode tersimpan selalu menang, juga dari kunci pengaturan lama. Jika tidak cocok dengan kartu, konsol serial mencetak satu baris yang menyebut mode yang harus dipilih. Pengaturan tersimpan yang rusak tetap menghentikan pembacaan sampai mode disimpan.
- Pertahankan waktu NTP yang sah saat restart terkendali, misalnya pergantian jalur kirim atau restart dari dashboard. Stasiun tanpa DS3231 yang dapat dipakai tetap mencatat jika jaringan tidak menjawab setelah restart. Umur waktu tetap dihitung dari jawaban NTP yang sebenarnya, dan waktu yang dibawa tidak pernah memperbaiki DS3231.
- Pakai jawaban NTP terakhir selama 72 jam, sebelumnya 6 jam. Stasiun tanpa DS3231 yang dapat dipakai tetap mencatat selama gangguan jaringan sampai tiga hari. Dengan asumsi 40 ppm, waktu bergeser sekitar 10 detik dalam rentang itu; ini belum diukur. DS3231 tetap hanya diperbaiki dari jawaban berumur kurang dari enam jam. Koreksi waktu ke depan dapat melewatkan satu catatan per jam atau checkpoint yang dilompatinya.
- Tambah server waktu opsional yang disetel lewat USB dengan `time-server`. Ketiga server bawaan berada di internet, sehingga stasiun tanpa DS3231 di jaringan tanpa internet tidak pernah mendapat waktu awal dan tidak mencatat apa pun. Server yang disetel dihubungi lebih dahulu, dan dua server bawaan pertama tetap menjadi cadangan. Baris kosong menghapusnya. Tanpa server yang disetel, tidak ada yang berubah.
- Sisihkan rekaman tersimpan yang ditolak website secara permanen (400, 409, 413, atau 415), lalu kirim rekaman di belakangnya. Sebelumnya satu checkpoint listrik atau rekaman gas per jam yang ditolak menahan seluruh alirannya. Rekaman itu tetap berada di arsip. Stasiun menawarkannya lagi setelah setiap restart dan setiap empat jam, lalu menghapusnya dari daftar setelah website menerimanya. Daftar ini tersimpan di flash dan memiliki 16 tempat untuk setiap jenis rekaman. Jika daftar penuh, aliran menunggu pada rekaman berikutnya yang ditolak seperti sebelumnya. Dashboard menampilkan jumlah yang disisihkan, dan `iot.recordsSetAside`, `iot.setAsideOldestDay`, serta `set_aside` pada baris `[Upload]` melaporkannya. Teks dashboard untuk kartu yang tidak cocok dengan mode meter tersimpan kini menyebut mode yang harus dipilih.
- Jangan berpindah ke LoRa karena website menolak rekaman tersimpan. Sebelumnya rekaman yang ditolak dihitung sebagai menunggu jalur ke website, sehingga stasiun dengan kredensial LoRa restart ke giliran LoRa setelah sepuluh menit meskipun website sehat. Rekaman yang ditahan karena jam stasiun mendahului jam website juga tidak memicu perpindahan. Tidak ada jawaban, galat server, dan pembatasan laju tetap dihitung seperti sebelumnya.
- Jangan mengirim rekaman dari masa depan setelah koreksi jam, baik lewat HTTPS maupun LoRa. Stasiun memilih ulang rekaman tersimpan berikutnya setiap kali jamnya berubah, dan menunggu sampai waktu pengambilan rekaman itu lewat. Sebelumnya rekaman seperti itu dapat dikirim sebelum waktunya. Tanpa jam yang sah, tidak ada rekaman tersimpan yang dipilih untuk LoRa, kini juga untuk daya. Setelah jam yang terlalu cepat dikoreksi, tidak ada rekaman gas per jam baru sampai waktu rekaman terbaru yang tersimpan tercapai, dan checkpoint yang sudah dilewati jam tetap ditandai terlewat. Perilaku ini tidak berubah.
- Tetap kirim heartbeat jika mode meter tersimpan tidak cocok dengan kartu website. Sebelumnya stasiun tidak mengirim apa pun, website menampilkannya offline, dan stasiun dengan kredensial LoRa restart ke giliran LoRa setiap sepuluh menit. Pembacaan tidak dikirim dalam keadaan ini, dan `active_meter_profile_mismatch` tetap terlihat.
- Akhiri giliran LoRa setelah 10 menit jika tidak ada Beacon gateway yang diterima. Setelah gangguan, giliran seperti itu dapat berlangsung sampai 60 menit meskipun website sudah kembali.
- Tolak halaman dashboard dengan 503 `low_memory` jika heap bebas kurang dari 24.576 byte. Sebelumnya hanya blok terbesar yang diperiksa, dan halaman saat login enterprise pada giliran LoRa dapat menyisakan terlalu sedikit memori untuk server web, yang menghentikan firmware.
- Lanjutkan pencatatan setelah ada sembilan file rusak dengan nama yang sama. Sebelumnya penulisan yang terpotong selama sekitar 20 detik menghabiskan nama `.bad` sampai `.bad9`, lalu stasiun tidak lagi menyimpan jam gas maupun file checkpoint daya, juga setelah restart. File rusak terbaru kini menggantikan `.bad9`. Salinan sertifikat Wi-Fi lama yang rusak juga tidak lagi menghalangi penyimpanan ulang sertifikat itu.
- Tetap simpan titik tren ketika flash tidak mengembalikan satu file harian dari ring tren. Sebelumnya file itu membuat seluruh ring tertutup setelah restart, dan titik hanya terkirim selama website dapat dijangkau. Setelah lima percobaan gagal selama sedikitnya satu menit, hari lain kini tetap berjalan. File itu tetap di tempatnya, dan titiknya dikirim ketika flash dapat mengembalikannya lagi.

## 4.2.0-rc.13

Diukur di papan uji tanpa meter pada 2026-12-23. [Validasi](docs/id/VALIDATION.md#2026-12-23--client-420-rc13-di-papan-uji)

- Atur sesi HTTPS, halaman dashboard, dan pemindaian Wi-Fi melalui satu pembagian heap dengan batas yang diturunkan dari komponen bernama. Pengiriman dan halaman bergantian jika heap tidak cukup untuk keduanya. Pengiriman yang menunggu atau kehabisan memori tidak lagi dihitung sebagai kegagalan jaringan. Stasiun PEAP tidak melayani halaman selama pengiriman. [Pembagian heap](docs/id/REFERENCE.md#heap-admission)
- Bebaskan sekitar 38,9 KB memori statis dan antrean, dihitung dari ukuran objek: log diagnostik dialokasikan oleh perintah diagnostik pertama, Meter Lab menyimpan satu salinan laporan, bukan tiga, dan buffer CA stasiun hanya ada saat dipakai. Task LoRa Energy Station v1 beserta antreannya hanya berjalan jika protokol itu diaktifkan.
- Coba lagi setiap 15 menit setelah heartbeat atau rekaman tersimpan ditolak, bukan berhenti sampai reboot. Sampel live yang ditolak tidak lagi menghentikan rekaman tersimpan. Titik tren tetap diambil apa pun status pengirimannya, dan rekaman per jam bergantian dengan antrean tren.
- Hentikan pelepasan titik tren setelah lima penolakan berturut-turut, dan lanjutkan melewati hari arsip dengan isi yang rusak tanpa mengubah filenya, baik lewat HTTPS maupun LoRa.
- Simpan hingga enam rekaman gas per jam di RAM saat penulisan flash gagal, tolak jam yang mendahului jam stasiun atau yang dipastikan website sebagai kesalahan jam, dan tunda restart transport menjelang pengambilan terjadwal. Antrean yang masih berkurang tidak lagi memicu perpindahan transport.
- Coba lagi jika file arsip gagal dibuka. File itu tidak lagi dianggap tidak ada atau rusak, yang sebelumnya dapat melewati satu hari, menghilangkan satu jam, atau memulai hari checkpoint kosong saat heap sedikit. File yang dilaporkan bermasalah oleh flash selama sedikitnya satu menit dianggap rusak. File yang rusak disimpan dengan nama pertama yang tersedia dari `.bad` sampai `.bad9` sehingga hari baru tetap dapat disimpan. Isi baru dianggap rusak setelah dua pembacaan salah berturut-turut, termasuk pada file tren lima menitan.
- Mempertahankan posisi upload HTTPS setelah registrasi website baru. Sebelumnya, perubahan `device_id`, `meter_id`, atau profil menghentikan semua rekaman tersimpan untuk seterusnya, sementara heartbeat dan pembacaan live tetap berjalan. Dua file posisi yang rusak kini membuat upload dimulai lagi dari rekaman tersimpan tertua dan tidak lagi menghalangi pemunduran jam.
- Kirim titik tren gas lima menitan yang masih menunggu setelah registrasi website baru. Sebelumnya, titik itu disembunyikan, tidak pernah dikirim, dan tidak dihitung.
- Mulai pengiriman LoRa setelah rekaman terakhir yang dikonfirmasi website lewat HTTPS. Sebelumnya, stasiun yang berpindah dari Wi-Fi ke LoRa dapat lebih dulu mengulang hingga 300 checkpoint atau 1.488 rekaman gas per jam.
- Muat ulang kursor pengiriman jika belum dapat dibaca, sehingga heap yang sedikit tidak lagi membuat rekaman lama dikirim ulang.
- Cetak baris `[Upload]`, `[HeapUse]`, dan `[HeapTLS]` di konsol serial dan tambahkan nilai RAM utama pada `[Heap]`. Baris `[HeapBoot]` menunjukkan heap yang dipakai setiap tahap startup. Baris `[Stack]` dan daftar proses mencakup task HTTPS.
- Dokumentasikan pengiriman ke endpoint website HTTPS yang kompatibel, termasuk server LAN dengan CA root privat, serta pengaturan Wi-Fi untuk SSID WPA2-Enterprise yang memakai PEAP/MSCHAPv2. Gunakan URL tanpa nama penyedia pada contoh konfigurasi.
- Gunakan pin Rev.5 pada diagram UART sebelum frame pertama diterima.

## 4.2.0-rc.12

- Simpan setiap titik tren gas lima menitan ke ring LittleFS 14 hari (4.032 slot dalam record CRC 32 byte, satu file yang hanya ditambah di akhir per hari UTC) begitu titik diambil, lalu kirim ulang titik yang belum dikonfirmasi mulai dari yang terlama setelah gangguan Wi-Fi, TLS, atau website. Kiriman ulang memakai isi dan event ID `gast_` yang sama sehingga website menghapus duplikatnya. Titik baru dilepas setelah website menerimanya, mengembalikan tanda terima duplikat, atau menolaknya secara permanen. Saat ring penuh, hari terlama ditimpa, dan titik yang lebih tua dari 14 hari tidak pernah dikirim ulang. Urutan unggah adalah heartbeat, titik tren terbaru, live, antrean tren, lalu arsip per jam. [Penyimpanan tren](docs/id/REFERENCE.md#record-formats)
- Perlebar jendela capture tren dari 30 menjadi 120 detik. Titik sebuah slot adalah sampel segar dan valid pertama yang diambil dalam dua menit pertamanya.
- Bandingkan permintaan **Read now** dengan jam perangkat yang sudah dikoreksi memakai selisih waktu website dari heartbeat terakhir, sehingga jam stasiun yang tertinggal beberapa detik tetap melayani permintaan.
- Laporkan `trendQueued`, `trendBacklogOldestUTC`, `trendBacklogDropped`, dan `trendResent` di bawah `iot` pada `/api/status`.
- Pemakaian LittleFS terburuk termasuk ring baru adalah 245 dari 480 blok, sehingga 49% partisi tetap kosong. [Validasi](docs/id/VALIDATION.md#simpan-lalu-kirim-tren-gas-untuk-420-rc12)

## 4.2.0-rc.11

- Laporkan lease live gas, umur sampel, penghitung keputusan, dan hasil POST melalui `/api/status` dan konsol serial. Sertakan heap minimum dan ukuran blok terbesar di `/api/status`.
- Tandai kecocokan prefiks ELF core dump tersimpan dengan build aktif dan bedakan bukti dump tersimpan dari reset terakhir.

## 4.2.0-rc.10

- Simpan satu salinan bersama log diagnostik 8 KiB untuk tampilan web, menggantikan salinan terpisah di view core 1, slot antrean dan handler HTTP. Ukuran item antrean turun dari 8.352 menjadi 160 byte, menghemat 8.192 byte penyimpanan antrean. RAM statis turun 8.352 byte. Kedua perubahan ini membebaskan sekitar 16 KiB untuk HTTPS sebelum memperhitungkan penggunaan RAM oleh mutex baru. Core 1 langsung mencoba lagi pada putaran berikutnya jika kunci sedang dipakai. `/api/diagnostic` mengembalikan field yang sama.

## 4.2.0-rc.9

- Jadikan wiring Rev.5 milik pemilik sebagai bawaan Heltec V3.4: TX UART1 GPIO42 ke DI RS485, RX GPIO40 dari RO, GPIO41 mengendalikan DE dan /RE yang disatukan, DS3231 tetap di GPIO6 SDA dan GPIO7 SCL, dan GPIO5 tetap mengendalikan buzzer aktif-LOW. Pada board stasiun, GPIO47 ke GPIO48 gagal uji loopback level maupun UART 9600 baud, sedangkan GPIO42 ke GPIO41, GPIO41 ke GPIO42 dan GPIO7 ke GPIO40 lulus; flow meter terbaca benar lewat RS485 pada GPIO biasa. GPIO47 dan GPIO48 tidak dipakai, dan pemeriksaan saat kompilasi menolaknya. Pasang pull-down 10 kΩ pada GPIO41. [Wiring Rev.5](docs/MANUAL.md#rev-5-wiring)
- Terapkan batas buffer RX Wi-Fi dinamis sebelum Arduino memulai driver Wi-Fi. Dengan begitu Arduino tidak mengembalikan nilai bawaan 32 buffer dan heap tersedia untuk HTTPS (PR #51).

## 4.2.0-rc.8

- Kirim tren gas lima menitan melalui HTTPS setelah heartbeat terautentikasi, meskipun tidak ada pengguna yang membuka kartu gas. Setiap titik memakai pembacaan segar dari 30 detik pertama slot UTC. Website menyimpan tren selama 14 hari dengan migrasi 014.
- Izinkan satu kali percobaan ulang untuk kegagalan sementara sebelum tenggat dua menit. Laporkan slot tren yang diterima dan dibuang di `/api/status`. Unggahan live gas menawarkan setiap sampel sekali dan memeriksa kembali umur sampel serta masa berlaku sesi live sebelum memulai HTTPS.

## 4.2.0-rc.7

- Pada stasiun lapangan dengan rc.6, seluruh 11 heartbeat HTTPS gagal dengan `heartbeat_tls_out_of_memory` saat heap internal bebas 46,6 KB dan blok terbesarnya 31,7 KB. Akibatnya, sumber di website tetap berstatus Unverified. HTTPS sekarang memakai buffer rekaman TLS bawaan ESP-IDF, yaitu 16 KB untuk data masuk dan 4 KB untuk data keluar. Pengaturan ini menghemat sekitar 12 KB per koneksi dan tetap mendukung rekaman masuk berukuran penuh.
- Perubahan itu saja masih kehabisan heap saat verifikasi sertifikat (`MPI_ALLOC_FAILED`, sisa heap minimum 64 byte). TLS sekarang juga memakai buffer rekaman dinamis ESP-IDF, yang mengalokasikan setiap rekaman sesuai ukuran sebenarnya (sekitar 4 KB untuk rekaman sertifikat website) dan melepaskannya setelah setiap tahap handshake. ESP-IDF mensyaratkan DTLS dimatikan untuk fitur ini, dan firmware tidak memakai DTLS. ESP-IDF mengaktifkan fitur ini melalui opsi linker `--wrap` yang tidak diwarisi oleh proses link Arduino, sehingga `tools/pio_tls_wrap.py` kini menambahkannya saat SDK hasil kompilasi mengaktifkan buffer dinamis. Build lapangan pertama belum memuatnya dan masih memakai buffer tetap; pemilik memastikan build itu tersambung, meski belum konsisten pada boot pertamanya.
- Loop Arduino dan handler HTTP memakai satu buffer snapshot meter bersama untuk menghemat sekitar 5.640 byte RAM statis. Loop memperbarui salinan tersebut setelah pemrosesan HTTP.

## 4.2.0-rc.6

- Perbaiki dashboard yang tertahan di **Connecting** dengan semua kontrol terkunci. ArduinoJson 7 menyimpan nilai `const char[N]` sebagai pointer, seolah-olah literal string. Status Adaptive-LoRa menyalin view-nya ke variabel lokal lalu mengisi `link.error` dari variabel itu, sehingga `/api/status` mencetak memori yang sudah dibebaskan, termasuk byte kontrol mentah, dan browser menolak JSON tersebut. Setiap array char yang ditulis ke respons JSON kini melewati `jsonText()`, sehingga ArduinoJson menyalin teksnya.
- Kurangi heap yang dibutuhkan satu permintaan dashboard. Diukur per permintaan di stasiun lapangan, `/api/status` memakai 26 sampai 31 KB dan kadang menyisakan kurang dari 1 KB, sehingga ponsel kedua dapat menghabiskan heap dan membuat firmware abort. `/api/status` kini dikirim dengan chunked transfer per bagian, array `meterProfiles` berukuran 13 KB dikirim satu profil demi satu profil, respons ditulis dalam segmen TCP penuh (2 x MSS) alih-alih potongan 512 byte, serta buffer driver Wi-Fi dan buffer kirim TCP per koneksi dibatasi di `custom_sdkconfig`. Isi JSON tidak berubah. Baris Serial `[HeapReq]` menyebut setiap permintaan yang menurunkan heap bebas di bawah 16 KB.
- Pertahankan status valid terakhir selama sembilan detik sebelum dashboard menyatakan stasiun tidak terjangkau, dan ulangi permintaan status yang gagal setelah 0,8 detik. Satu balasan lambat pada access point yang sibuk tidak lagi mengunci pengaturan.
- Jawab pemuatan ulang dashboard dengan `304 Not Modified` memakai entity tag yang dihitung dari byte aset saat boot, sehingga refresh tidak lagi mengirim ulang sekitar 240 KB per ponsel dan menghentikan loop OLED dan buzzer. Pada stasiun lapangan dua ponsel yang memuat dashboard membuat heap bebas minimum turun hingga 224 byte.
- Tutup koneksi alih-alih abort ketika heap terlalu rendah untuk mengirim dokumen JSON yang sudah jadi. Build pra-rilis rc.6 yang menambahkan task layar terpisah dan batas pengiriman kehabisan heap dan menahan respons di stasiun lapangan; keduanya dihapus sebelum rilis.

## 4.2.0-rc.5

- Perbaiki restart berulang ketika DS3231 tidak menjawab. Core dump dari stasiun lapangan menunjukkan `meter-acquisition` tertahan selamanya di `TwoWire::end()`. Restart bus dari rc.3 berjalan setiap lima detik; setelah `Wire.begin()` gagal karena heap habis, `endTransmission()` kembali tanpa melepas mutex Wire dan `Wire.end()` berikutnya terkunci sampai watchdog task me-reset board. Bus kini dimulai sekali, diperiksa dengan probe alamat yang senyap sebelum setiap pembacaan, dan tidak pernah di-restart saat berjalan. Modul yang tidak ada diperiksa ulang dengan jeda 5 detik hingga 5 menit dan hanya mencatat satu baris setiap perubahan status. Dashboard menampilkan `rtc_not_responding` beserta pin yang perlu diperiksa. [Wiring](docs/id/MANUAL.md#rev-5-wiring)
- Cegah watchdog task akuisisi menginterupsi format LittleFS dari dashboard, tampilkan saat format berjalan, dan sediakan laporan penyimpanan baca-saja. Jika kedua blok superblock LittleFS kosong, boot melaporkan `no_superblock` dan menawarkan format berkonfirmasi tanpa percobaan ulang lebih dulu. [Pemulihan penyimpanan](docs/id/MANUAL.md#storage-after-a-power-cut)
- Unduhan core dump kini menampilkan kesalahannya di halaman alih-alih menyimpannya sebagai berkas, membaca dump melalui API partisi, dan menolak lebih awal saat memori rendah. Sampel heap dari proses sebelumnya disimpan melewati reset watchdog atau panic, dan baris `[Heap]` dicetak setiap menit. [Diagnosis crash](docs/id/MANUAL.md#crash-diagnosis)
- Bebaskan 23 KB RAM statis dengan mengalokasikan buffer sertifikat, pemulihan jam dan perintah yang jarang dipakai hanya saat diperlukan. Pada stasiun lapangan heap bebas saat idle naik dari 28 KB menjadi 51 KB dan blok terbesar dari 18 KB menjadi 31 KB, sehingga tersedia ruang untuk dashboard dan klien Wi-Fi.

## 4.2.0-rc.4

- Simpan bukti restart tanpa kabel serial. Saat boot firmware membaca alasan reset dan ringkasan core dump ESP-IDF, menyimpan delapan alasan reset terakhir dalam catatan NVS ber-CRC, dan menampilkan task yang mengalami fault, program counter serta backtrace di halaman Device. Core dump mentah hanya dapat diunduh atau dihapus dari klien yang terhubung ke access point stasiun dengan token sesi, karena berisi RAM. [Diagnosis crash](docs/id/MANUAL.md#crash-diagnosis)
- Baca hasil scan Wi-Fi langsung dari driver, tanpa membiarkan callback scan Arduino mengalokasikan salinan seluruh daftar access point di heap. Scan tidak lagi memanggil ulang server HTTP saat menyalin hasil.
- Wajibkan percobaan mount yang gagal pada boot saat ini sebelum dashboard atau halaman pemulihan headless menawarkan atau menerima format LittleFS. Pemeriksaan partisi kosong kini berupa helper yang diuji secara native, dan format langsung menargetkan partisi `spiffs` yang sudah diverifikasi.
- Coba ulang catatan gas per jam yang masih menunggu di RAM setelah beralih ke mode Power. Nilai tekanan dan aliran negatif didekode sebagai tidak tersedia, sesuai yang sudah dijelaskan panduan flow meter.
- Jaga pengiriman checkpoint dan catatan per jam tetap berjalan ketika satu catatan tersimpan tidak mungkin diterima. HTTPS dan Adaptive-LoRa menyimpan catatan itu secara lokal, melaporkannya, lalu melanjutkan ke catatan berikutnya. Jika konfirmasi lebih tua dari ring gas 62 hari, pengiriman melaporkan celah tersebut dan melanjutkan dari jam tertua yang masih tersimpan.

## 4.2.0-rc.3

- Perbaiki restart saat dashboard dibuka. Log crash di lapangan menunjukkan `operator new` gagal di `WebServer::sendHeader` ketika `/api/status` memegang seluruh dokumen JSON beserta salinan `String` penuh. Respons JSON besar kini dialirkan per 512 byte dengan panjang yang dihitung lebih dulu, checkpoint status dibangun langsung di tempat, route besar yang dipolling menjawab `503 low_memory` jika heap bersambung tidak cukup, dan server menolak request alih-alih mem-parse-nya saat heap tidak cukup untuk argumennya.
- Hentikan banjir error I2C DS3231. Setelah tiga kali gagal membaca, bus RTC diinisialisasi ulang dan diperiksa setiap lima detik, karena driver I2C sebaliknya tetap berada di `ESP_ERR_INVALID_STATE` dan setiap siklus akuisisi menunggu timeout.
- Inisialisasi partisi LittleFS yang terhapus total saat boot. Penghapusan seluruh chip sebelum flashing membuat partisi bernilai `0xFF` semua, sehingga tidak lagi tampil sebagai filesystem rusak. Partisi yang berisi byte lain tetap memerlukan pemulihan terkonfirmasi lewat dashboard atau tombol fisik. [Pemulihan storage](docs/id/MANUAL.md#dashboard-storage-recovery)

## 4.2.0-rc.2

- Perbaiki bunyi terus-menerus dari modul buzzer yang dipicu level LOW. GPIO5 dibuat HIGH di awal `setup()` dan output PWM dibalik, sehingga modul diam di luar melodi awal dan alarm. [Wiring](docs/id/MANUAL.md#rev-5-wiring)
- Jalankan client Adaptive-LoRa v7 sebagai stack LoRa yang dapat dipilih. Task core 0 menjalankan link upstream yang tidak diubah hanya saat stack ini dipilih, core 1 mengirim checkpoint power atau rekaman gas per jam setelah cursor LoRa yang terverifikasi, dan dashboard menyimpan credential client, menolak file gateway, serta menerapkan protokol setelah reset. Radio tetap memakai profil upstream 915,0 MHz. [Client Adaptive-LoRa v7](docs/id/MANUAL.md#adaptive-lora)
- Kembalikan dashboard terang, navigasi beranimasi, dan pemutaran ulang RS485 dari UI November. Sajikan Inter dan Overused Grotesk dari flash. Tambahkan muat ulang LittleFS, format dengan konfirmasi, dan restart dari dashboard, serta batasi waktu penerimaan request di jaringan lokal. [Panduan dashboard](docs/id/MANUAL.md#dashboard-pages)
- Tambahkan catatan stasiun yang teruji untuk client Adaptive-LoRa: pilihan stack LoRa dua bank yang kembali ke wire v1, gerbang ketat untuk CSV credential client dari upstream yang menolak credential gateway, dan cursor pengiriman LoRa yang terikat ke credential. [Catatan di stasiun](docs/id/MANUAL.md#adaptive-station-records)
- Kompilasi sumber Adaptive-LoRa wire v7 dari revisi yang dipatok untuk Heltec dan periksa integritas setiap berkasnya di CI. [Dependensi build Adaptive-LoRa](docs/id/MANUAL.md#adaptive-lora)
- Tetapkan [payload aplikasi LoRa v1](docs/id/REFERENCE.md#lora-application-payload) dalam batas 32 byte pada link adaptive. Pengujian di komputer memverifikasi JSON HTTPS yang identik untuk checkpoint listrik dan gas per jam, serta JSON telemetri dengan nilai arus binary32.
- Pertahankan heartbeat HTTPS terautentikasi setelah penolakan payload pembacaan terkonfirmasi. Setelah perangkat menyala atau jam perangkat berubah, tahan pembacaan langsung dan arsip sampai heartbeat baru memberikan acuan waktu yang dapat digunakan dan menunjukkan bahwa jam perangkat mendahului jam situs paling banyak 240 detik. [Uplink HTTPS](docs/id/MANUAL.md#diagnose-https-delivery)

## 4.2.0-rc.1

- Gunakan waktu SNTP yang masih berlaku saat DS3231 tidak dapat menyediakan waktu pencatatan yang lolos pemeriksaan hari rekaman. RTC yang valid tetap menjadi pilihan utama. API status dan OLED menampilkan sumber aktif. NTP dapat memperbaiki RTC yang terdeteksi tetapi tidak valid sekali per boot jika hari rekaman tetap terlindungi. [Desain jam](docs/id/REFERENCE.md#design-decisions-and-limitations)
- Tambahkan pilihan untuk menyimpan sidik jari sertifikat server pertama pada Enterprise PEAP. Perangkat menyimpan sertifikat RADIUS pertama yang dipakai saat autentikasi untuk tiap SSID yang didaftarkan. Sertifikat pengganti diblokir hingga sidik jarinya disetujui lewat AP pemulihan. Bundle publik tetap menjadi pilihan bawaan. [Wi-Fi Enterprise](docs/id/MANUAL.md#enterprise-wifi)
- Mainkan melodi singkat saat boot yang dapat dimatikan dan alarm dua nada yang berselang. Kontrol mute yang sudah ada tetap membisukan alarm. [Wiring buzzer](docs/id/MANUAL.md#rev-5-wiring)

Ringkasan mengutamakan pembacaan dan status terbaru. Mode listrik menampilkan energi, arus jika didukung, serta daya atau faktor daya. Mode gas menempatkan dial, alarm, dan grafik per jam di halaman yang sama. Rincian meter dan aktivitas RS485 dibuka saat diperlukan. Dashboard mengikuti tema perangkat dan menyesuaikan tabel checkpoint untuk HP sempit. Panduan Inggris dan Indonesia kini mengutamakan wiring, pengaturan awal, ekspor, dan pemecahan masalah.

## 4.1.0-rc.1

Menambah pemilihan Meter listrik atau Flow meter turbin gas yang tersimpan. Mode flow memakai peta CDAB yang diidentifikasi di lapangan melalui transport FC03 bersama, dengan pengaturan serial, gauge langsung, dan alarm yang dapat diatur. Mode ini mencatat volume kumulatif pada pergantian jam RTC, menampilkan konsumsi WIB di dashboard dan OLED, serta mengirim catatan per jam dan pembacaan langsung sesuai permintaan pengguna melalui worker HTTPS. [Panduan flow meter](docs/id/MANUAL.md#gas-flow-operation)

Mode listrik mempertahankan format checkpoint dan pengiriman kWh yang sudah ada. Untuk node flow, daftarkan `gas-turbine` di situs, letakkan header unduhan di `firmware/include/` tanpa perubahan, lalu build image Heltec untuk node tersebut. Aktifkan fitur gas di situs dan terapkan migrasi 013 sebelum menyambungkan node. Setiap heartbeat yang diterima melaporkan selisih jam RTC terhadap situs, dan dashboard memberi peringatan jika selisihnya lebih dari 10 detik. [Pendaftaran ke situs](docs/id/MANUAL.md#provision-a-website-node)

## 4.0.0-rc.1

Release candidate pertama untuk Heltec WiFi LoRa 32 V3.4 menggantikan deployment ESP32-S3 DevKit. Build memakai flash 8 MB, RAM internal, dan USB-UART bawaan. Modbus, RTC, serta buzzer pasif dengan PWM mengikuti perfboard Rev.3. OLED bawaan memakai pengontrol I²C sendiri dan tombol USER tunggal. LED monokrom menunjukkan ketersediaan akses Wi-Fi lokal.

Wi-Fi menyediakan dashboard dalam mode AP, client dengan pemulihan AP, atau dual. Enterprise PEAP tetap memvalidasi sertifikat dan waktu melalui TLS di RAM internal. SX1262 bawaan pada 915 MHz menggunakan protokol gateway Energy Station v1 yang terautentikasi. Pada rilis baru LoRa awalnya nonaktif dan uplink HTTPS pengembangan belum diprovisi.

Profil meter, format checkpoint yang sudah tersimpan, dan jadwal WIB tetap kompatibel pada level format. Ekspor arsip dari board lama sebelum migrasi. Layout flash 8 MB memerlukan deployment baru ke board pengganti. Lihat [panduan flashing](docs/id/MANUAL.md#compatible-target) dan [hasil verifikasi](docs/id/VALIDATION.md).

### Penamaan versi

Software memakai SemVer. Versi mayor menandai perubahan kontrak deployment atau kompatibilitas. Versi minor menambahkan kemampuan yang kompatibel. Versi patch memperbaiki masalah tanpa mengubah kompatibilitas. Sufiks `-rc.N` menandai kandidat sebelum verifikasi selesai. Target `heltec-v3.4` dan protokol Energy Station v1 punya versi tersendiri. Nama ZIP memuat versi software dan target, misalnya `midea-energy-station-4.0.0-rc.1-heltec-v3.4.zip`.
