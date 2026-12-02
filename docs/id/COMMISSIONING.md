# Commissioning dan uji penerimaan

[English](../COMMISSIONING.md) · **Bahasa Indonesia**

Mulai dari model dan setelan serial yang terpasang. Untuk Fort, sketch ModbusMaster mandiri berhasil membaca meter dengan transceiver manual dan GPIO4 sebagai kendali arah. Gunakan susunan tersebut pada station terpasang dan catat hasil pengujiannya. [Profil meter listrik](METER_PROFILES.md) · [Pengaturan flow meter](FLOW_METER.md)

## Penerimaan checkpoint

Sebelum penerimaan di lapangan, cocokkan tanggal RTC serta WIB dengan acuan operator/meter. Biarkan logger menyala melewati checkpoint nyata dengan HP terputus dan router tidak tersedia, kemudian hubungkan belakangan untuk membandingkan angka kumulatif tersimpan, timestamp aktual serta CSV dengan observasi meter. Sepuluh jadwal diuji lewat injeksi jam pada tes native, tanpa memundurkan jam produksi untuk membuat rekaman lampau.

Setelah mengekspor rekaman hari uji, lakukan power-cycle terencana dan periksa bahwa baris tersimpan tidak berubah. Meter yang tidak tersedia sepanjang jendela lima detik harus menghasilkan Terlewat, bukan angka yang diambil belakangan. Periksa arsip saat hari berganti, unduhan hari sebelumnya, tanggal pada kedua halaman capture OLED serta peringatan storage tanpa menimpa hari yang belum diarsipkan. Pemeriksaan fisik ini melengkapi tes CRC/fault native dan mock browser.

## Uji meja sebelum ke panel

Nyalakan Heltec tanpa Serial Monitor, masuk ke AP, lalu periksa versi firmware dan target pada footer. Uji OLED, USER dan buzzer pasif. Jika arsip gagal dimuat, ikuti prosedur fisik pada [pemulihan storage](POWER_LOSS.md).

Saat A/B dilepas, jalankan diagnostik terbatas dan simpan hasilnya. RX pada kondisi itu berasal dari jalur lokal. Untuk uji loopback UART Rev.3, lepas kabel TTL modul dan hubungkan TX GPIO47 ke RX GPIO48 sementara. Hasilnya harus dikenali sebagai echo request dan ditolak. Lepas jumper dan sambungkan lagi modul sebelum menguji meter.

## Meter Fort

Ikuti [wiring Rev.3](WIRING.md), lalu samakan ID, baud, dan parity dengan CONi. Jalankan setiap perintah di tabel melalui **Input perintah + Jalankan perintah** di web. Simpan **OUTPUT** yang memuat TX/RX mentah serta hasil 0x00 pada probe 0x0058. Salin hasil itu ke chat bantuan jika diperlukan.

| Perintah | Yang dibandingkan |
| --- | --- |
| `status`, lalu `intermediate` | Format, arah, dan hasil probe intermediate |
| `reg 0042 2`, `reg 006A 2`, `reg 0080 1` | Tegangan, daya, dan frekuensi dengan halaman meter yang sesuai |
| `reg 0082 2` | Counter impor sekunder. Periksa pembilang PT, penyebut PT, dan CT secara terpisah. |
| `primary` | Kandidat urutan word float dengan hasil meter fisik |

Exception dengan CRC sah membuktikan kontak protokol. Penerimaan data dan skala memerlukan balasan register sah dan pembandingan dengan meter.

## Scan, interval dan pemulihan

Uji ID yang diketahui pada format tersimpan sebelum memperluas rentang. Hasil memerlukan dua transaksi sah, tidak diterapkan otomatis dan mempertahankan direction saat disimpan. Pembatalan perlu memutus penantian dan memulihkan koneksi. Counter error tidak dipakai sebagai sensor hadirnya komponen.

Benarkan waktu HP sebelum sinkronisasi, lalu periksa WIB terhadap RTC serta setelah restart. Catat batas interval pagi/petang yang lengkap, interval yang sengaja terputus dan pelestarian baris lengkap. RTC invalid, perubahan rasio, gap atau reset counter tidak boleh menghasilkan konsumsi lengkap. Ekspor CSV serta pemulihan backup saat uji putus daya perlu diverifikasi secara terencana.

## Catatan penerimaan

Simpan versi/commit, modul dan mode wiring, setting meter, word mentah, perbandingan display, RTC, sampel interval/CSV serta headroom heap/stack. Persentase core merupakan bantuan sampling tick, bukan profiler instruksi, dan latensi beberapa klien AP tetap perlu diuji pada perangkat. [VALIDATION](VALIDATION.md) memisahkan penerimaan tersebut dari hasil compiler/native/browser lokal.

Dari panel Wi-Fi web, uji AP, client dan mode gabungan pada jaringan 2,4 GHz yang diketahui. Catat IP DHCP, tenggang AP 15 detik pada mode client serta fallback saat router diputus. Periksa pemakaian ulang password, penolakan kredensial invalid, pemulihan setelah reboot dan subnet router yang bertabrakan dengan 192.168.4.0/24. Pastikan polling UART berjalan selama reconnect lalu kembalikan mode deployment yang dipilih.

Pada mode gabungan, ulangi uji dengan router yang memakai kanal berbeda dari kanal awal AP perangkat, yaitu kanal 6. Catat apakah ponsel dapat mengikuti perpindahan kanal atau perlu tersambung kembali. Hubungkan empat klien AP, lalu coba sambungkan perangkat kelima sebelum mengosongkan satu slot. Pastikan ponsel dapat membuka dashboard lokal setelah memilih untuk tetap terhubung meski jaringan tidak memiliki internet. Jika perangkat reset saat ada lalu lintas Wi-Fi, catat alasan reset pada log boot dan periksa catu daya di papan selama pengujian. Firmware memakai daya pancar Wi-Fi bawaan SDK. [Koneksi dan pemulihan dashboard](WEB.md#membuka-aplikasi-dan-memilih-wi-fi)

Atur screensaver OLED ke sepuluh detik dan tunggu animasinya. Tahan USER lebih dari 900 ms untuk membangunkan layar dan periksa bahwa mute serta navigasi tetap pada keadaan semula. Lepas dan tekan USER lagi untuk menguji fungsi biasa. Periksa rotasi, penyimpanan waktu idle setelah reboot, dan opsi menonaktifkan animasi. Periksa akses dashboard serta akuisisi selama satu putaran animasi.
