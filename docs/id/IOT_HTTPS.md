# Uplink HTTPS pengembangan

[Bahasa Inggris](../IOT_HTTPS.md) · **Bahasa Indonesia**

Image Heltec publik berfungsi sebagai logger lokal dan tidak memuat kredensial HTTPS. Uplink pengembangan opsional memakai kontrak ingest perangkat, dengan validasi sertifikat server, hostname, dan waktu. Header kredensial lokal hanya digunakan pada build privat untuk uji perangkat. Tool packaging menolak header tersebut.

Heltec menggunakan DRAM internal untuk TLS. Periksa heap internal bebas, ukuran blok berurutan terbesar, kode transport, dan respons heartbeat untuk memastikan keterjangkauan endpoint. Lakukan pengukuran saat Wi-Fi, LoRa, dan browser berjalan. Field PSRAM dipertahankan untuk kompatibilitas API dan bernilai nol pada Heltec. Penerimaan data memerlukan balasan server yang terverifikasi. Lihat [validasi](VALIDATION.md) untuk uji yang masih perlu dilakukan.
