# Wi-Fi Enterprise

[Bahasa Inggris](../ENTERPRISE_WIFI.md) · **Bahasa Indonesia**

Heltec memakai PEAP dengan EAP-MSCHAPv2. Firmware memeriksa rantai sertifikat RADIUS, masa berlaku, key usage, dan nama DNS server yang dikonfigurasi. SDK menggunakan bundle CA publik lengkap secara bawaan. Untuk PKI internal, unggah CA dalam format PEM. TLS memakai RAM internal Heltec, sehingga kecukupan heap saat handshake perlu diuji pada board.

1. Masuk ke AP lokal Energy Station. Buka **Perangkat & arsip → Wi-Fi**, lalu pilih **Client + AP recovery** atau **AP + client**.
2. Pindai atau masukkan SSID, pilih **Enterprise**, lalu isi akun dan nama DNS RADIUS yang tepat dari IT. Gunakan outer identity otomatis kecuali IT memberi nilai tersendiri. Unggah CA privat melalui pengaturan lanjutan bila diperlukan.
3. Atur jam DS3231 sebelum menghubungkan station. Simpan dan tunggu delapan detik untuk pergantian koneksi. Panel menampilkan tahapan autentikasi dan DHCP. Lihat IP aktif pada halaman OLED **WI-FI / LORA**.
4. Status online membutuhkan event GOT_IP baru yang cocok. Periksa lease dan akses dashboard dari IP baru, lalu ulangi setelah router terputus. Ikuti [validasi](VALIDATION.md) untuk penerimaan hardware.

Kredensial baru hanya dikirim lewat AP lokal yang dilindungi. Login tersimpan yang tidak berubah dapat dicoba ulang dari kedua antarmuka lokal. Status HTTP tidak mengembalikan kredensial. AP bawaan memakai WPA2 dan NVS standar menyimpan kredensial tanpa enkripsi.
