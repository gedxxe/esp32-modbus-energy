# OLED dan tombol USER

[Bahasa Inggris](../OLED.md) · **Bahasa Indonesia**

Tekan singkat **USER** untuk berpindah halaman. Pada mode listrik, halaman menampilkan energi, checkpoint pagi, checkpoint sore, Wi-Fi/LoRa, dan diagnostik. Pada mode gas, dua halaman awal menampilkan debit standar dan 24 batang konsumsi per jam.

![Ilustrasi halaman OLED](../assets/oled-pages.svg)

Tahan USER sekitar satu detik pada halaman checkpoint listrik untuk berpindah slot. Pada halaman lain, tindakan ini mengubah status senyap alarm. Jika layar sedang idle, tekanan pertama hanya membangunkan layar dan membuka halaman awal. Atur waktu idle di **Perangkat & arsip**.

Halaman **WI-FI / LORA** menunjukkan IP AP dan station, serta apakah LoRa nonaktif, belum siap, menunggu ACK terautentikasi, atau sudah dipasangkan. Ubah pengaturan koneksi dari dashboard di browser. LED GPIO35 menyala saat jalur Wi-Fi AP atau station tersedia.

Saat boot, OLED menahan gambar pembuka selama tiga detik sebelum menampilkan progres. Wi-Fi dan pembacaan meter tetap mulai saat OLED tidak terdeteksi. Layar 128 × 64 dan DS3231 memakai pengontrol I²C yang berbeda. Gunakan `OLED_ROTATE_180` untuk memutar layar. [Konfigurasi board](../../firmware/include/board.h)
