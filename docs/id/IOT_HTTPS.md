# Uplink HTTPS pengembangan

[Bahasa Inggris](../IOT_HTTPS.md) · **Bahasa Indonesia**

## Daftarkan perangkat

1. Di halaman Perangkat IoT admin situs, daftarkan meter yang terpasang dan pilih profil yang sama dengan dashboard lokal. Meter gas juga memerlukan fitur gas dan migrasi situs. [Pendaftaran gas](FLOW_METER.md#daftarkan-node-ke-situs)
2. Unduh `iot_credentials.local.h` milik perangkat dan simpan tanpa perubahan di `firmware/include/`. Build `heltec_v3` untuk perangkat tersebut. Jaga kerahasiaan header dan image hasil build. Paket publik tidak memuat header dan mencatat data secara lokal.
3. Sambungkan station ke Wi-Fi. Pastikan situs menerima heartbeat terautentikasi dan pembacaan untuk profil yang dipilih.

## Periksa pengiriman

TLS memvalidasi sertifikat server, hostname, dan waktu. Periksa kode transport dan respons heartbeat yang terverifikasi sebelum menyatakan data telah diterima. Ukur heap internal bebas dan blok berurutan terbesarnya saat Wi-Fi, LoRa, dan browser aktif. Field PSRAM bernilai nol pada Heltec. [Uji lapangan](VALIDATION.md)
