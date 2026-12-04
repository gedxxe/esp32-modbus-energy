# Menghubungkan stasiun ke website

[Bahasa Inggris](../WEBSITE_CONNECTION.md) · **Bahasa Indonesia**

Panduan ini membawa satu stasiun Heltec dari registrasi website yang masih kosong sampai pembacaan pertama diterima. Isinya berlaku untuk power meter dan flow meter turbin gas, menjelaskan nama atau ID mana yang dipakai di tempat mana, dan memuat kode status yang menunjukkan apa yang perlu diperbaiki. Detail protokol tetap ada di [uplink HTTPS](IOT_HTTPS.md), [flow meter turbin gas](FLOW_METER.md) dan `docs/iot.md` milik website. Halaman ini hanya merangkainya sesuai urutan kerja seorang engineer.

## Tiga jenis identitas

Satu stasiun membawa tiga identitas yang saling terpisah. Tertukarnya identitas ini adalah penyebab paling umum unggahan ditolak, jadi tentukan ketiganya sebelum mendaftarkan apa pun.

| Identitas | Tempat mengatur | Format | Fungsi |
| --- | --- | --- | --- |
| Sumber website: `device_id`, `meter_id`, `meter_profile` | Dialog **Add meter** di website, lalu dikompilasi ke firmware dari header yang diunduh | 1 sampai 64 karakter `A-Z a-z 0-9 _ -`, diawali huruf atau angka | Mengautentikasi unggahan HTTPS dan mengikatnya ke satu meter dan satu profil. Tidak dapat diubah setelah registrasi. |
| Device ID perangkat keras | Diturunkan firmware dari MAC pabrik | 12 karakter heksadesimal, misalnya `A1B2C3D4E5F6` | Nama AP dan hostname unik, `energy-a1b2c3d4e5f6`. Tidak pernah dikirim ke website sebagai `device_id`. |
| ID radio LoRa: network, node, gateway | Pengaturan LoRa di dashboard lokal | Angka 16 bit. Gateway bawaan `1`, node bawaan `2` | Mengalamatkan frame radio. Tidak berhubungan dengan ID website. |

Nama kartu di website (`display_name`, maksimal 80 karakter) adalah label keempat yang hanya bersifat tampilan. Nama ini bisa diganti kapan saja tanpa menyentuh firmware.

## Tentukan nama sebelum registrasi

`device_id`, `meter_id` dan `meter_profile` tidak dapat diedit setelah registrasi. Nama yang salah berarti sumber harus diarsipkan lalu didaftarkan ulang, dan riwayat lama tetap berada di ID lama. Gunakan pola yang tetap masuk akal ketika jumlah perangkat bertambah.

| Kolom | Pola yang disarankan | Contoh |
| --- | --- | --- |
| `device_id` | `<pabrik>-<area>-<jenis>-<nn>` dengan huruf kecil | `uniland-a-gas-01`, `jre-mdp1-pwr-03` |
| `meter_id` | Model meter dan slave ID Modbus | `pm5110-s1`, `turbine-s1` |
| `meter_profile` | Persis sama dengan kunci profil di firmware | `schneider-pm5100-dr`, `gas-turbine` |
| Nama kartu | Teks bebas untuk operator | `UNILAND Gedung A inlet gas` |

Jangan pernah memakai ulang `device_id` untuk stasiun fisik lain, meskipun sumber lama sudah diarsipkan. Website mengenali sebuah event dari `device_id` ditambah `event_id`, sehingga ID yang dipakai ulang dapat bertabrakan dengan event lama yang tidak dapat diubah dan menghasilkan `EVENT_CONFLICT`.

Kunci profil harus sama dengan mode meter yang tersimpan di stasiun. Firmware mengenali kunci berikut untuk sumber baru.

| Meter | Kunci profil |
| --- | --- |
| Fort | `fort` |
| Habuer | `habuer` |
| Acrel ADL400 | `acrel-adl400` |
| Acrel ACR10R-DxxTE | `acrel-acr` |
| Acrel APM800/801/810 | `acrel-apm` |
| Schneider PM5110, kWh Delivered + Received | `schneider-pm5100-dr` |
| Flow meter turbin gas | `gas-turbine` |

`schneider-pm5100` dan `adl400-legacy` hanya menjaga data arsip tetap terbaca. Jangan mendaftarkan sumber baru dengan kunci tersebut.

## Satu stasiun, satu binding

Satu stasiun mengompilasi tepat satu binding website. Jika mode meter atau profil power yang tersimpan berbeda dari `meter_profile` yang dikompilasi, uploader berhenti dengan `active_meter_profile_mismatch` dan tidak mengirim apa pun. Ini mencegah data power masuk ke sumber gas atau sebaliknya. Untuk memindahkan board dari power ke gas, daftarkan sumber kedua dengan `gas-turbine`, unduh headernya, build dan flash ulang image, lalu simpan **Gas turbine flow meter** pada **Meter mode**. Arsip power di board tetap utuh.

## Siapkan deployment website

Operator website menyelesaikan langkah ini satu kali per deployment. Periksa setiap butir sebelum memprovisi stasiun pertama, karena stasiun tidak dapat membedakan migrasi database yang belum diterapkan dari jaringan yang bermasalah.

1. `APP_ORIGIN` dan `IOT_PUBLIC_ORIGIN` berisi origin HTTPS publik yang persis, tanpa path dan tanpa garis miring di akhir. Endpoint ingest adalah origin tersebut ditambah `/api/iot-ingest`.
2. `IOT_ENABLED=1`. Sumber gas juga memerlukan `IOT_GAS_ENABLED=1` dan migrasi `013_iot_gas_live.sql`. Tombol **Read now** untuk sumber power memerlukan `IOT_MANUAL_REFRESH_ENABLED=1` dan migrasi `010`.
3. Stasiun harus dapat menjangkau endpoint tanpa login interaktif. Preview Vercel yang dilindungi deployment authentication menjawab dengan halaman 401 miliknya sendiri, dan firmware melaporkannya sebagai `heartbeat_401_upstream_protection`. Gunakan domain produksi atau domain development tanpa proteksi untuk perangkat.
4. Firmware memvalidasi sertifikat server dengan bundle CA publik ESP-IDF dan tidak pernah mengikuti redirect. Daftarkan hostname akhir, bukan domain yang mengalihkan ke hostname tersebut.

## Provisi stasiun power meter

1. Di dashboard lokal stasiun, buka **Meter setup**, pilih meter yang terpasang lalu simpan. Bandingkan kWh live dengan layar meter sebelum melanjutkan. Stasiun yang membaca register salah akan mengunggah angka yang salah dengan tanda tangan yang valid.
2. Di website, buka **Smart Meter Reading**, pilih **Add meter**, pilih pabrik dan kunci profil dari tabel di atas, lalu isi `device_id` dan `meter_id`.
3. Unduh header privat `iot_credentials.local.h` selagi dialog masih menampilkan kunci. Kunci hanya ditampilkan satu kali. Jika hilang, gunakan **Replace key** lalu unduh header baru.
4. Salin header tanpa diubah ke `firmware/include/iot_credentials.local.h`. Git mengabaikan file ini. Jangan menempelkan kunci ke chat, screenshot, pesan commit atau issue tracker.
5. Build dan flash image `heltec_v3` dari direktori `firmware` sesuai [panduan flashing](FLASHING.md). Header ikut dikompilasi, sehingga setiap stasiun memerlukan build sendiri.
6. Hubungkan stasiun ke Wi-Fi melalui pengaturan jaringan di dashboard lokal dan pastikan jam valid. TLS memerlukan waktu yang benar.
7. Buka `/api/status` atau panel status dashboard dan tunggu sampai `iot.error` bernilai `heartbeat_accepted`. Kartu di website berubah menjadi **Connected** dalam satu heartbeat, biasanya 60 detik.
8. Tunggu checkpoint berikutnya pada 06:00, 06:30, 07:00, 07:30, 08:00, 17:00, 17:30, 18:00, 18:30 atau 19:00 WIB, atau pembacaan live sepuluh menitan. Bandingkan nilai di website dengan layar meter.

## Provisi stasiun flow meter gas

Ikuti langkah power dengan perbedaan berikut.

1. Simpan **Gas turbine flow meter** pada **Meter mode** di stasiun lalu periksa standard flow dan total terhadap layar meter.
2. Daftarkan sumber di website dengan profil `gas-turbine`. Deployment harus memiliki `IOT_GAS_ENABLED=1` dan migrasi 013.
3. Setelah flashing, kartu seharusnya menampilkan **Connected** dalam sekitar 15 detik, karena heartbeat gas berjalan lebih sering daripada heartbeat power.
4. Buka kartu gas di browser. Selama kartu terlihat, website memberikan jendela live dan stasiun mengirim sampel baru kira-kira setiap dua detik. Menutup atau menyembunyikan kartu mengakhiri jendela tersebut.
5. Rekaman per jam pertama tiba sesaat setelah jam UTC bulat berikutnya. Jam yang terlewat tetap kosong dan tidak pernah diperkirakan.
6. Setelah migrasi 014 diterapkan, website mencatat titik tren gas pada slot UTC lima menitan tanpa bergantung pada jendela live. Stasiun memakai sampel dari 30 detik pertama setiap slot dan menghentikan percobaan ulang pada tenggat dua menit. Grafik menampilkan celah saat titik tidak tersedia.

## Membaca status stasiun

`/api/status` melaporkan uploader di bawah `iot`. `phase` bernilai 0 saat unggahan nonaktif, 1 saat idle atau sehat, 2 saat request berjalan, 3 saat menunggu retry dan 4 saat diblokir sampai penyebabnya diperbaiki. `iot.error` menyebut keadaan saat ini dan `iot.heartbeatError` menyimpan kegagalan heartbeat terakhir agar tetap terlihat.

Untuk sumber gas, `iot.trendSent` menghitung slot yang dikonfirmasi website dan `iot.trendDropped` menghitung percobaan tren yang dibuang sejak boot, sekali per slot. `iot.lastTrendUTC` adalah detik Unix UTC terjadwal dari tren terakhir yang dikonfirmasi, atau nol sampai konfirmasi pertama. Jika migrasi tren belum diterapkan, jumlah slot yang dibuang dapat bertambah sementara heartbeat, live, dan unggahan per jam terus berjalan.

| Status | Arti | Tindakan |
| --- | --- | --- |
| `iot_header_not_compiled` | Build tidak berisi `iot_credentials.local.h` | Letakkan header di `firmware/include/` lalu build ulang |
| `iot_binding_invalid`, `iot_bearer_length_invalid`, `iot_endpoint_path_invalid` | Header telah diedit atau terpotong | Unduh header baru dan jangan mengeditnya |
| `waiting_for_wifi_rtc` | Belum ada koneksi station atau jam belum valid | Periksa pengaturan jaringan dan status jam di dashboard lokal |
| `waiting_for_meter_mode` | Belum ada mode meter terverifikasi yang tersimpan | Simpan mode meter di stasiun |
| `active_meter_profile_mismatch` | Mode meter tersimpan berbeda dari profil yang dikompilasi | Simpan mode sesuai header, atau flash image yang dibuat untuk meter ini |
| `heartbeat_accepted` | Kontak terautentikasi berjalan | Tidak ada. Pembacaan mengikuti jadwalnya sendiri |
| `heartbeat_accepted_waiting_for_meter` | Kontak website berjalan tetapi belum ada pembacaan Modbus yang baru | Periksa kabel RS485 dan pengaturan meter |
| `heartbeat_device_unauthorized` | Website menolak kunci | Kunci telah diganti atau sumber telah dihapus. Unduh header baru lalu flash ulang |
| `heartbeat_401_upstream_protection`, `heartbeat_403_upstream_protection` | Proxy atau proteksi deployment yang menjawab, bukan aplikasi | Gunakan domain khusus perangkat tanpa proteksi |
| `heartbeat_binding_mismatch`, `cloud_binding_mismatch` | `meter_id` atau `meter_profile` berbeda dari catatan website | Build ulang dengan header milik sumber ini |
| `heartbeat_endpoint_not_found`, `heartbeat_redirect_blocked` | Host salah atau domain melakukan redirect | Daftarkan origin HTTPS akhir |
| `heartbeat_cloud_disabled` | `IOT_ENABLED` mati di website | Minta operator website mengaktifkannya |
| `gas_website_setup_required` | Website belum memiliki tabel atau grant gas | Terapkan migrasi 013 dan set `IOT_GAS_ENABLED=1` |
| `heartbeat_tls_certificate_rejected` | Masalah sertifikat atau jam | Periksa jam terlebih dahulu, lalu sertifikat domain |
| `heartbeat_tls_out_of_memory` | Heap internal yang bersambung tidak cukup untuk TLS | Laporkan nilai heap di `iot` beserta fitur yang aktif |
| `heartbeat_rate_limited`, `http_rate_limited` | Lebih dari 120 request per menit untuk sumber ini | Pastikan hanya satu stasiun yang memakai `device_id` ini |
| `checkpoint_window_hold` | Unggahan berhenti sejenak di sekitar checkpoint power | Tidak ada. Unggahan berlanjut setelah jendela selesai |
| `clock_ahead_of_website` (4.2.0-rc.2 ke atas) | Jam stasiun lebih cepat lebih dari 240 detik dibanding website, sehingga pembacaan ditahan sementara heartbeat tetap berjalan | Koreksi jam stasiun. Pembacaan berlanjut setelah heartbeat berikutnya diterima |
| `clock_reference_unknown` (4.2.0-rc.2 ke atas) | Jam stasiun baru berubah, atau heartbeat terakhir yang diterima tidak membawa waktu website yang dapat dipakai | Tidak ada jika hilang setelah heartbeat berikutnya. Jika menetap, periksa versi website |
| `event_id_conflict` | Event ID sudah ada dengan isi berbeda | Hentikan dan selidiki. Biasanya karena `device_id` dipakai ulang |
| `archive_window_exceeded` | Lebih dari 30 hari checkpoint power belum diakui | Ekspor arsip lokal dan rekonsiliasi dengan operator website |

Mulai 4.2.0-rc.2, pembacaan juga menunggu heartbeat pertama yang diterima setelah setiap boot dan setelah setiap perubahan jam stasiun. Penolakan isi pembacaan (`review_binding_or_payload`, `event_id_conflict` dan sejenisnya) mengaktifkan `iot.readingsBlocked` dan menghentikan pembacaan sampai reboot, sementara heartbeat menjaga kartu tetap **Connected** sehingga penyebabnya tetap terlihat. Penolakan terkonfirmasi terhadap heartbeat itu sendiri mengaktifkan `iot.heartbeatBlocked` dan menghentikan semuanya sampai reboot.

`iot.clockSkewSeconds` adalah waktu website dikurangi waktu stasiun, diukur pada setiap heartbeat yang diterima. Website menolak pembacaan yang bercap waktu lebih dari lima menit di masa depan, jadi jam stasiun yang terlalu cepat harus dikoreksi sebelum pembacaan dapat diterima. Gunakan **Sync RTC from this browser** dari komputer yang jamnya benar.

### Status live gas

Pada `GET /api/status`, `iot.liveUntilUTC` adalah batas waktu dari ACK gas terakhir yang diterima, `iot.liveLeaseSeenUTC` mencatat kapan batas waktu positif terakhir didekode, dan `iot.liveIntervalSeconds` adalah interval dari ACK. Batas waktu nol berarti ACK tersebut tidak memberikan lease. Perubahan sumber waktu atau galat unggahan juga dapat membatalkan lease aktif di stasiun.

`liveAttempts` menghitung awal POST. `liveAccepted` dan `liveFailures` menghitung hasil, sedangkan `liveLastHttp` dan `liveLastError` menjelaskan hasil terakhir. HTTP nol berarti permintaan tidak menghasilkan status HTTP. `liveDropped` mengelompokkan keputusan yang dilewati menjadi `stale`, `noLease`, `noSample`, atau `sameSample`. Worker menghitung setiap perubahan alasan dan setiap sampel berbeda dengan alasan yang sama. Kondisi yang bertahan tanpa sampel baru dihitung sekali.

`lastLiveSentUTC`, `lastLiveCapturedUTC`, dan `lastLiveSampleAgeMs` mencatat awal POST dan sampel yang dipilih. `lastGasSampleQueuedUTC` mencatat waktu antre sampel gas segar terbaru yang dikonsumsi worker, sedangkan `lastGasSampleAgeMs` adalah umurnya sejak respons Modbus. Cap waktu menggunakan detik UTC. Nilai nol berarti cap waktu belum tersedia. Field heap `heap`, `heapMin`, dan `heapLargest` menggunakan byte.

Baca **OUTPUT Arduino IDE Serial Monitor** pada **115200 baud**. Baris `[Gas live status]` muncul tiap menit selama worker gas berjalan. Urutan `drops` adalah stale/no lease/no sample/same sample, dan `effective` adalah batas waktu lokal yang aktif. Salin OUTPUT ke percakapan dukungan saat melaporkan masalah.

## Identitas LoRa

Link LoRa onboard bersifat opsional dan nonaktif secara bawaan. Link ini tidak menggantikan binding website. Saat ini link memakai protokol wire v1 yang dijelaskan di [protokol LoRa](LORA_PROTOCOL.md) dan berkomunikasi dengan firmware gateway yang terpisah.

| Pengaturan | Aturan |
| --- | --- |
| Network ID | Nilai yang sama di gateway dan semua stasiun yang berbagi gateway tersebut |
| Gateway ID | ID milik gateway, bawaan `1`. Semua stasiun menunjuk ke nilai yang sama |
| Node ID | Unik per stasiun di dalam satu network. Jangan biarkan beberapa stasiun memakai nilai pabrik `2` |
| Key | Kunci 32 byte yang hanya dibagi antara stasiun ini dan gatewaynya, dimasukkan melalui dashboard yang terotorisasi |

Simpan tabel sederhana yang memetakan setiap node ID LoRa ke `device_id` website-nya. Gateway yang meneruskan pembacaan ke website membutuhkan pemetaan ini, dan ID radio saja tidak pernah membuktikan sebuah frame milik sumber website yang mana. Aturan praktisnya, beri nomor node sesuai akhiran `nn` pada `device_id`, misalnya node `3` untuk `uniland-a-gas-03`.

Mulai 4.2.0-rc.2 stasiun dapat memakai protokol terjadwal Adaptive-LoRa v7 sebagai pengganti wire v1. Pilih di panel **Adaptive-LoRa v7** setelah menyimpan credential client milik stasiun, lalu reset stasiun. Client ID mengikuti registry Adaptive-LoRa, sehingga dengan gateway `1` client ID yang dapat dipakai adalah `2` sampai `129`, dan tabel node ke `device_id` yang sama tetap berlaku. [Client Adaptive-LoRa v7](ADAPTIVE_LORA.md)

Setiap slot Adaptive-LoRa membawa satu rekaman dalam format [payload aplikasi LoRa v1](LORA_APP_PAYLOAD.md). Gateway mengubahnya menjadi JSON website yang sama dengan yang akan dikirim stasiun lewat HTTPS.

## Jaga kerahasiaan kunci

Bearer key adalah satu-satunya rahasia yang memungkinkan stasiun menulis ke website. Kunci tersimpan sebagai teks biasa di header privat dan di flash stasiun yang membawanya. Simpan header di luar repositori, berikan setiap stasiun hanya image miliknya, dan ganti kunci di website jika board hilang atau diserahkan ke pihak lain. Mengganti kunci langsung menghentikan unggahan dari image lama dengan `heartbeat_device_unauthorized`.
