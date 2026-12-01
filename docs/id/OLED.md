# OLED dan tombol USER

[Bahasa Inggris](../OLED.md) · **Bahasa Indonesia**

Layar bawaan 128 × 64 dan DS3231 eksternal memakai pengontrol I²C yang berbeda. OLED menahan gambar pembuka selama tiga detik sebelum animasi progres. Wi-Fi dan pembacaan meter tetap mulai jika layar gagal terdeteksi. Orientasi awal mengikuti layar bawaan dan bisa diputar melalui `OLED_ROTATE_180` di [board.h](../../firmware/include/board.h).

![Ilustrasi halaman OLED](../assets/oled-pages.svg)

Tekan singkat **USER** untuk berpindah antara halaman energi, checkpoint pagi, checkpoint sore, Wi-Fi/LoRa, dan diagnostik. Tahan sekitar satu detik pada halaman checkpoint untuk melihat slot berikutnya, atau pada halaman lain untuk mengubah mute alarm. Tekanan yang membangunkan OLED hanya mengembalikan halaman energi. Atur waktu idle di **Perangkat & arsip**.

Halaman **WI-FI / LORA** menunjukkan IP AP dan station, serta apakah LoRa nonaktif, belum siap, menunggu ACK terautentikasi, atau sudah dipasangkan. Ubah pengaturan koneksi dari dashboard di browser. LED GPIO35 menyala saat jalur Wi-Fi AP atau station tersedia.
