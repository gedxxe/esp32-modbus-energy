# Checkpoint kWh terjadwal

[English](../CHECKPOINTS.md) · **Bahasa Indonesia**

## Data yang disimpan

Checkpoint menyimpan angka kWh kumulatif dari profil meter yang dipilih pada jadwal tertentu. Jika 07.00 tercatat 128.400,000 kWh dan 07.30 tercatat 128.408,000 kWh, kedua angka asli tetap tersedia pukul 09.20. Selisih yang dapat ditampilkan adalah 8,000 kWh.

Saat checkpoint berlangsung, logger harus menyala, memiliki waktu valid, dan menerima pembacaan yang sah. Hasil disimpan di flash Heltec. Pencatatan tetap berjalan saat router, HP, dan browser terputus.

## Jadwal harian

Tanggal arsip serta jadwal memakai WIB, UTC+7. DS3231 menyimpan UTC.

| Pagi | Sore |
| --- | --- |
| 06.00 | 17.00 |
| 06.30 | 17.30 |
| 07.00 | 18.00 |
| 07.30 | 18.30 |
| 08.00 | 19.00 |

![Jadwal checkpoint dan penyimpanan lokal](../assets/checkpoint-schedule.svg)

Jadwal berada pada `CAPTURE_MINUTES` di [checkpoint_log.h](../../firmware/include/checkpoint_log.h), dengan schema terpisah dari sembilan interval lama. Rilis ini tidak mengubah batas interval hasil interpolasi menjadi checkpoint mentah. Pencatatan baru dimulai ketika firmware baru berjalan, sehingga waktu yang sudah terlewat sebelum pemasangan tidak dapat direkonstruksi.

## Mengambil rekaman setelah jadwal lewat

1. Hubungkan HP ke **Midea Engineering-XXXXXXXXXXXX**, password **betahdijre12345**, lalu buka **http://192.168.4.1**. Alamat lokal client juga dapat dipakai pada mode client atau gabungan.
2. Buka **Ringkasan → Checkpoint kWh terjadwal** dan periksa tanggal rekamannya. Pilih Pagi atau Sore untuk melihat lima baris. Kolom angka meter berisi kWh kumulatif, sedangkan Dibaca pada menunjukkan waktu respons aktual dalam WIB.
3. Pilih **Unduh CSV checkpoint** untuk menyimpan hari yang ditampilkan. Untuk hari sebelumnya, buka **Rekaman checkpoint sebelumnya**, pilih tanggal lalu unduh CSV. Rentang retensi adalah hari tersimpan terbaru beserta hari-hari yang tersedia sebelumnya, sebanyak 31 hari kalender.
4. Aktifkan **Tampilkan selisih antar-checkpoint** jika membutuhkan konsumsi antar-rekaman. Tampilan awal tetap berupa angka meter asli. Pada OLED, tekan singkat USER untuk memilih halaman capture pagi atau sore dan tahan USER untuk berpindah di antara lima rekaman beserta tanggalnya.

Baris Tercatat tidak ditimpa lagi pada hari itu, dan menyimpan waktu aktual serta keterlambatan pembacaan. Menunggu berarti checkpoint belum difinalisasi. Terlewat berarti tidak ada pembacaan sah dalam jendela penerimaan. Badge penyimpanan mengacu pada hari rekaman, sehingga tanggal perlu diperhatikan ketika penyimpanan sedang melaporkan backlog.


## Timing dan penerimaan

Akuisisi normal menargetkan dua detik. Dari dua detik sebelum checkpoint yang belum terisi sampai lima detik setelahnya, task akuisisi memprioritaskan kWh dibanding pembacaan daya serta nilai pembanding, dan menunda refresh rasio jika rasio yang ada masih valid. Retry checkpoint menargetkan 250 ms dengan tetap mengikuti jarak request dan timeout terbatas pada transport bersama. Backoff handshake tidak menghalangi pembacaan energi langsung pada periode prioritas tersebut.

Checkpoint menerima pembacaan sah pertama dengan bracket dari sumber waktu aktif (DS3231 atau NTP) yang dimulai pada atau setelah jadwal, lalu selesai paling lambat lima detik sesudah jadwal. Urutan waktu harus benar, rentang bracket maksimal dua detik serta durasi monotonic maksimal 2500 ms. Pencatat memakai basis energi dari profil terpilih. PT dan CT tervalidasi diterapkan sekali pada counter sekunder, sedangkan nilai kWh primer dari meter langsung dicatat. Nilai mentah dan faktor skala disimpan bersama nilai kumulatif `double`.

Pembacaan DS3231 beresolusi satu detik dan meter memperbarui counternya secara internal. Label 07.00 tidak mengklaim sampling atomik tepat 07:00:00.000. Kedua timestamp bracket serta keterlambatan respons disimpan agar observasi aktual terlihat. Checkpoint mentah tidak diinterpolasi, tidak diisi nol ketika gagal, dan tidak diisi belakangan memakai angka di luar jendelanya.

Hilangnya atau berpindahnya sumber waktu, daya terputus, pembacaan tidak tersedia atau maintenance aktif dapat membuat checkpoint terlewat. Sinkronisasi NTP berumur kurang dari enam jam dapat menyediakan waktu yang valid saat DS3231 tidak tersedia. Dashboard melaporkan saat pencatatan memerlukan sumber waktu, sementara pembacaan langsung dapat berlanjut. Data uji diagnostik tidak masuk rekaman produksi. Koreksi jam tidak menimpa baris yang sudah tercatat maupun terlewat, dan tanggal yang mendahului rekaman tersimpan ditolak.

## Selisih merupakan data turunan

Ada empat pasangan berurutan dalam setiap shift, sehingga tersedia delapan kemungkinan selisih sehari. Tidak ada pengurangan dari 08.00 ke 17.00. Kedua endpoint harus tercatat, mempunyai metadata meter/serial/rasio yang sama serta generasi pencatatan kontinu yang sama. Reboot, reset yang terdeteksi, perubahan setting maupun gap sampel berlebih membuat selisih yang melintasi gangguan tidak tersedia tanpa menghapus angka mentah.

Selisih yang sah mewakili perubahan di antara waktu pembacaan aktual, yang dapat sedikit berbeda dari label jadwal. Selisih yang tidak tersedia dibiarkan kosong pada CSV dan ditampilkan sebagai tanda pisah di UI. Sembilan interval lama tetap mempunyai aturan tersendiri dan dapat dibuka melalui **Jadwal interval sebelumnya dan analisis** atau diekspor lewat `/api/export`.

## Penyimpanan dan pemulihan

Core 1 menjadi pemilik tunggal mutasi rekaman serta Preferences. Setiap hari dikodekan menjadi 446 byte dengan schema 3 little-endian eksplisit, penanda jadwal, nomor hari/revisi/generasi, sepuluh baris berukuran tetap dan CRC16. Format tidak bergantung pada padding struktur C++. Setiap rekaman menyimpan waktu UTC bracket, counter raw, kWh kumulatif, metadata serial, rasio serta generasi kontinuitas. Decoder memeriksa CRC, schema, kalender, batas waktu dan kesesuaian angka dengan sumbernya.

Record yang berubah segera ditulis ke key NVS `captures` serta `/c<day>.bin` pada LittleFS. File sementara yang sudah di-flush diperiksa sebelum dipasang, dengan kebijakan rename yang mempertahankan backup saat operasi gagal. Saat boot, pemulihan membandingkan record sah dari NVS, arsip, backup, file sementara serta hari sebelumnya. Data rusak tidak memicu format otomatis.

Jika filesystem gagal mengarsipkan satu hari, satu hari sebelumnya dapat dilindungi lewat `capture_prev` sementara hari berjalan memakai `captures`. Pergantian berikutnya diblokir bila akan menimpa hari lama yang belum berhasil diarsipkan. UI menampilkan kebutuhan pemeriksaan storage dan mempertahankan data yang tersedia untuk diunduh. Storage gagal dicoba kembali, sementara record NVS yang sudah tersimpan identik tidak ditulis ulang pada setiap retry. Arsip yang berhasil mengikuti rentang retensi 31 hari.

Jika checkpoint tersimpan melampaui batas kontrak unggahan, website akan menolaknya secara permanen. Karena itu HTTPS dan Adaptive-LoRa menyimpan catatan tersebut hanya secara lokal, melaporkan `power_checkpoint_payload_invalid` (HTTPS) atau menambah `skippedInvalid` (Adaptive-LoRa), lalu melanjutkan ke checkpoint berikutnya agar catatan selanjutnya tidak tertahan. Catatan lokal tetap tersedia untuk ekspor CSV.

Upgrade mempertahankan key NVS `day` serta `/d<day>.csv` milik interval lama. Konfirmasi format fisik setelah mount gagal menghapus arsip filesystem, termasuk hari checkpoint, sehingga unduh data yang masih tersedia terlebih dahulu. Perilaku putus daya NVS serta filesystem masih perlu diterima pada perangkat melalui [COMMISSIONING](COMMISSIONING.md).

## API dan CSV

`/api/status` membawa proyeksi `checkpoints` hari tersimpan terbaru. Endpoint baca `/api/checkpoints?day=<day>` mengembalikan satu hari, dan tambahan `&format=csv` mengunduhnya. `/api/history?kind=checkpoints` mencantumkan hari tersedia, termasuk record NVS saat filesystem gagal. Endpoint history/export lama mempertahankan format intervalnya.

Kolom CSV meliputi tanggal, shift, jadwal WIB, waktu bracket aktual, keterlambatan respons, kWh kumulatif, counter raw sekunder, PT numerator/denominator, CT, slave ID, baud/parity, status serta selisih opsional dari checkpoint sebelumnya. Kolom kosong berarti data tidak tersedia, bukan nol. Nama file diawali `fort-checkpoints-` agar mudah dibedakan dari CSV interval lama.


Schema 3 memakai baris 42 byte dan record harian 446 byte, dengan profil pada byte 38 serta ID meter bernama pada byte 40–41. Schema 1/2 tetap dibaca dengan baris 40 byte dan ukuran 426 byte semula. Capture lama mendapat ID nol. Ekspor CSV menambahkan `saved_meter_id` dan selisih tidak melintasi pergantian inventory. Baca [Pencarian meter](METER_DISCOVERY.md) untuk alokasi ID dan pemulihan registry.
