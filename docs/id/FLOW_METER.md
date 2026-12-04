# Flow meter turbin gas

[Bahasa Inggris](../FLOW_METER.md) · **Bahasa Indonesia**

## Pilih dan baca meter

1. Sambungkan A dan B meter ke modul RS485 Rev.3. Cocokkan setelan serial dengan menu komunikasi meter. [Wiring Rev.3](WIRING.md)
2. Buka **Koneksi meter → Mode meter** dan pilih **Flow meter turbin gas**. Isi ID, baud, serta interval polling. Atur skala dial dan simpan. Periksa **Aktif di perangkat** untuk memastikan setelan sudah diterapkan.
3. Bandingkan debit standar dan total dengan tampilan meter. Atur jenis tekanan dari menu meter. Untuk jalur LPG, atur densitas dan koreksi kompresibilitas sesuai LPG.

Unit tanpa mode tersimpan memulai dalam mode Meter listrik. Record mode versi 1 mempertahankan mode dan skala sebelumnya serta memakai nilai awal berikut untuk pengaturan baru.

| Pengaturan | Nilai awal | Nilai yang diterima |
| --- | --- | --- |
| ID slave Modbus | 1 | 1 sampai 247 |
| Baud | 9600 | 1200, 2400, 4800, atau 9600 dengan 8N1 |
| Interval polling | 1.000 ms | 1.000 sampai 60.000 ms |
| Skala penuh gauge | 50 Nm³/h | 1 sampai 10.000.000 Nm³/h |
| Rollover totalizer | 100.000.000 Nm³ | 1 sampai 1.000.000.000 Nm³ |

Ringkasan menampilkan umur sampel di dekat debit standar dan dial. Total standar, debit aktual, tekanan dalam kPa, dan suhu juga terlihat. Angka tetap tampil jika debit melampaui skala. Angka dan jarum hilang jika sampel gagal atau kedaluwarsa. Nol tetap ditampilkan sebagai pembacaan. Opsi reduced motion meniadakan animasi jarum.

## Profil Modbus

Peta register diidentifikasi dari tangkapan respons di lapangan dan dibandingkan dengan tampilan meter. Transport FC03 bersama membaca 12 word dari alamat PDU 0. Panjang, fungsi, slave, dan CRC diperiksa sebelum mendekode nilai Float32 CDAB. [Kontrak data lapangan](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/docs/DATA_CONTRACT.md) · [Fixture tangkapan respons](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/tests/field_frames.hpp)

| PDU berbasis nol | Field | Satuan |
| --- | --- | --- |
| 0 | Suhu | °C |
| 2 | Tekanan | kPa |
| 4 | Debit aktual | m³/h |
| 6 | Debit standar | Nm³/h |
| 8 dan 10 | Komponen high dan low total | Direkonstruksi menjadi Nm³ |

Kondisi standar ialah 293,15 K (20 °C) dan 101,325 kPa. Total dihitung sebagai `double(high) × 100 + double(low)`. Decoder menolak komponen total non-finite, high pecahan atau di luar batas, dan low di luar [0, 100). Frame dengan total valid tetap menyediakan total jika pembacaan lain tidak tersedia. Nilai non-finite dan nilai tekanan atau debit negatif dibiarkan kosong di dashboard, tidak dihitung untuk alarm ambang, dan tidak dikirim melalui HTTPS. Suhu negatif yang finite tetap diterima. Timeout respons adalah 450 ms. Setelah tiga kegagalan, jeda antarpercobaan menjadi sekurang-kurangnya lima detik. Sampel kedaluwarsa pada umur 3,5 detik.

## Catatan per jam dan alarm

DS3231 menyimpan UTC dan menjadi sumber waktu saat valid. Sinkronisasi NTP yang masih berlaku dapat menyediakan UTC saat RTC tidak tersedia. Mode flow memulai request baru pada setiap pergantian jam dan mencatat hasil jika diterima dalam dua detik sejak request dan lima detik sejak pergantian jam. Pembacaan yang gagal tepat di pergantian jam dicoba ulang setelah 500 ms selama jendela lima detik masih terbuka. Jam yang tidak valid, jendela pembacaan yang terputus, atau tidak adanya pembacaan valid di dalam jendela akan menghasilkan celah. LittleFS mempertahankan arsip bergilir 62 hari berisi catatan tetap dengan CRC dan pemulihan staging setelah listrik padam. Dashboard menampilkan konsumsi 24 atau 48 jam dan OLED menampilkan 24 batang per jam, dengan label waktu WIB.

Konsumsi satu jam adalah selisih antara total saat jam dimulai dan total saat jam berikutnya dimulai. Jika total dalam rentang yang dikonfigurasi turun dari lebih dari 90% modulus ke kurang dari 10%, volume yang tersisa sebelum rollover dijumlahkan dengan total baru. Jam dibiarkan kosong jika salah satu catatan hilang atau terjadi penurunan lain.

Jika filesystem sedang sibuk saat arsip ditulis, logger mencoba kembali menyimpan catatan tersebut meski mode sudah berganti menjadi Power. Catatan yang masih menunggu di RAM dapat hilang sebelum tahap penyimpanan ke flash terverifikasi. Pencatatan memerlukan DS3231 yang valid atau sinkronisasi NTP berumur kurang dari enam jam. Dashboard melaporkan saat sumber waktu tidak tersedia, sementara pembacaan langsung masih dapat tampil.

Jika modulus diubah, gunakan nilai yang sama di dashboard dan pada pengaturan deployment situs `IOT_GAS_ROLLOVER_NM3` agar hasil konsumsi per jam sama. Pengaturan situs berlaku untuk seluruh deployment.

Aktifkan alarm tekanan rendah, tekanan tinggi, debit standar tinggi, atau kehilangan koneksi di **Mode meter → Alarm flow**. Semua berawal dari kondisi nonaktif. Alarm ambang memakai histeresis yang bisa diatur dan memerlukan tiga sampel berturut-turut untuk aktif atau pulih secara bawaan. Alarm koneksi aktif setelah sepuluh detik tanpa sampel sah secara bawaan. Alarm pulih saat jumlah sampel baru yang disetel tercapai.

Alarm aktif tampil di OLED dan dashboard. Perubahannya juga dicatat di log serial. Tahan USER pada mode Flow atau gunakan kontrol mute untuk membisukan suara sambil tetap menampilkan alarm.

## HTTPS dan perubahan mode

Jika konfirmasi HTTPS terakhir yang terverifikasi lebih tua dari ring 62 hari, jam di antaranya sudah tidak ada di stasiun. Pengunggah melaporkan `gas_archive_window_exceeded` dan melanjutkan dari jam tertua yang masih tersimpan sehingga pengiriman berlanjut dan tidak macet. Adaptive-LoRa mengikuti aturan yang sama. Ekspor atau unggah catatan sebelum stasiun offline lebih dari 61 hari.

Worker HTTPS yang sama memerlukan sumber terdaftar sebagai `gas-turbine` untuk mode Flow. Profil yang berbeda memblokir pengiriman dan ditampilkan pada status IoT. Catatan per jam masuk antrean setelah penyimpanan flash terverifikasi dan dikonfirmasi lewat ID UTC, misalnya `gas_20261201T05Z`. Salinan lokal tetap tersedia. Pengiriman catatan per jam, yang menyimpan kursor konfirmasi ke flash, ditahan mulai 15 detik sebelum setiap pergantian jam sampai 20 detik sesudahnya. Pengiriman live tetap berjalan pada periode itu. Worker mengirim heartbeat setiap 15 detik secara bawaan dan mengikuti interval server antara 10 sampai 60 detik. Pengguna yang sedang melihat data di situs membuka jendela pengiriman singkat. Selama jendela itu worker mengirim pembacaan segar pada interval yang diminta, 1 sampai 10 detik dengan nilai umum dua detik. Respons pembatasan laju pada heartbeat, unggahan live, atau unggahan per jam menghentikan pengiriman live hingga ada konfirmasi terautentikasi berikutnya. Pengiriman live menyertakan alarm aktif jika ada sampel segar.

Setiap heartbeat yang diterima membandingkan sumber waktu aktif dengan `server_time` dari situs. `/api/status` melaporkan selisihnya sebagai `iot.clockSkewSeconds` (null sebelum heartbeat pertama diterima). Jendela live diukur dengan jam situs, sehingga selisih RTC beberapa detik tidak memotongnya. Jika selisih lebih dari 10 detik, dashboard menampilkan peringatan. Gunakan **Sinkronkan RTC dari browser** pada komputer dengan jam yang benar. NTP hanya dapat memperbaiki RTC yang terdeteksi tetapi tidak valid. Percobaan dilakukan sekali per boot dengan perlindungan hari rekaman.

Tren mengirim satu pembacaan segar dari 30 detik pertama setiap slot UTC lima menitan, meskipun kartu gas tidak dibuka. Setiap titik memerlukan volume standar kumulatif dan laju aliran standar. Worker memprioritaskan heartbeat yang jatuh tempo, disusul tren, live, dan pengiriman arsip per jam. Jika terjadi kegagalan sementara, worker dapat mencoba lagi sekali dengan isi yang sama bila percobaan itu bisa dimulai sebelum slot berumur dua menit. Unggahan yang dimulai sebelum tenggat masih dapat dikonfirmasi saat respons tiba sesudahnya. Grafik menunjukkan celah untuk slot tanpa unggahan yang diterima. Website menyimpan riwayat tren selama 14 hari dengan migrasi 014. Worker menawarkan setiap sampel live sekali serta memeriksa batas umur lima detik dan masa berlaku sesi live sebelum memulai HTTPS.

`/api/status` menampilkan `iot.trendSent` untuk slot yang dikonfirmasi dan `iot.trendDropped` untuk percobaan yang dibuang sejak boot, dihitung sekali per slot. Slot tanpa percobaan yang memenuhi syarat hanya muncul sebagai celah. `iot.lastTrendUTC` berisi detik Unix UTC terjadwal dari slot tren terakhir yang dikonfirmasi, atau nol sebelum konfirmasi pertama.

### Daftarkan node ke situs

1. Pastikan penerimaan IoT aktif pada deployment situs, `IOT_GAS_ENABLED=1`, dan migrasi 013 (`013_iot_gas_live.sql`) sudah diterapkan. Tren lima menitan juga memerlukan migrasi 014 (`014_iot_gas_trend.sql`).
2. Di halaman Perangkat IoT admin, buka **Tambah meter**, pilih **Flow meter turbin gas** (`gas-turbine`), lalu daftarkan sumber ini.
3. Unduh header sekali unduh `iot_credentials.local.h` yang ditampilkan bersama kunci. Letakkan di `firmware/include/` tanpa perubahan. Simpan header dan hasil build perangkat secara privat.
4. Build firmware `heltec_v3` dan pasang image khusus perangkat sesuai panduan Heltec. [Panduan flashing](FLASHING.md)
5. Buka dashboard lokal. Pilih dan simpan **Flow meter turbin gas** di **Mode meter**, sambungkan perangkat ke Wi-Fi, dan atur RTC jika diperlukan. Jika dashboard menampilkan profil yang berbeda, pilih meter yang sesuai dengan header atau build dengan header untuk meter yang diinginkan.
6. Di situs, pastikan kartu menunjukkan **Terhubung**. Buka kartu dan biarkan halaman terlihat untuk memulai pembacaan live. Catatan per jam pertama dapat muncul setelah pergantian jam berikutnya jika pembacaannya valid.

Setelah transaksi aktif selesai, penyimpanan perubahan mode memindahkan UART1 ke reader yang dipilih dan menghapus pembacaan langsung sebelumnya. Checkpoint, arsip, dan frame LoRa listrik tetap memakai satuan dan format listrik. Arsip listrik yang selesai tetap tersedia di **Perangkat & arsip**. Jika record mode tersimpan tidak dapat dipulihkan, simpan mode secara eksplisit untuk melanjutkan pembacaan.

`/api/status` mempertahankan field `meterSource` dan `gas.sample` yang sudah ada. Status menambah `meterSource.flow` untuk pengaturan tersimpan dan memberi `gas.alarms`, `gas.archiveReady`, serta `gas.hourly` dalam mode Flow. Objek riwayat memuat waktu akhir UTC dan 48 nilai konsumsi berurutan dalam Nm³. Nilai yang hilang dikirim sebagai null. POST terautentikasi ke `/api/meter-source` mengantrekan penyimpanan. HTTP 202 mengonfirmasi penerimaan perintah, dan hasil perintah mengonfirmasi penyimpanan terverifikasi.
