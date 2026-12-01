# Wi-Fi Enterprise

[Bahasa Inggris](../ENTERPRISE_WIFI.md) · **Bahasa Indonesia**

Heltec memakai PEAP dengan EAP-MSCHAPv2. Firmware memeriksa rantai sertifikat RADIUS, masa berlaku, key usage, dan nama DNS server yang dikonfigurasi. SDK menggunakan bundle CA publik lengkap secara bawaan. Untuk PKI internal, unggah CA dalam format PEM. TLS memakai RAM internal Heltec, sehingga kecukupan heap saat handshake perlu diuji pada board.

1. Masuk ke AP lokal Energy Station. Buka **Perangkat & arsip → Wi-Fi**, lalu pilih **Client + AP recovery** atau **AP + client**.
2. Pindai atau masukkan SSID, pilih **Enterprise**, lalu isi akun dan nama DNS RADIUS yang tepat dari IT. Gunakan outer identity otomatis kecuali IT memberi nilai tersendiri. Unggah CA privat melalui pengaturan lanjutan bila diperlukan.
3. Periksa jam perangkat sebelum menghubungkan station. Pemeriksaan masa berlaku sertifikat membutuhkan DS3231 yang valid atau sinkronisasi NTP yang masih berlaku. Simpan dan tunggu delapan detik untuk pergantian koneksi. Panel menampilkan tahapan autentikasi dan DHCP. Lihat IP aktif pada halaman OLED **WI-FI / LORA**.
4. Status online membutuhkan event GOT_IP baru yang cocok. Periksa lease dan akses dashboard dari IP baru, lalu ulangi setelah router terputus. Ikuti [validasi](VALIDATION.md) untuk penerimaan hardware.

Kredensial baru hanya dikirim lewat AP lokal yang dilindungi. Login tersimpan yang tidak berubah dapat dicoba ulang dari kedua antarmuka lokal. Status HTTP tidak mengembalikan kredensial. AP bawaan memakai WPA2 dan NVS standar menyimpan kredensial tanpa enkripsi.

## Mempercayai sertifikat server pertama

Bundle CA publik adalah pilihan bawaan. Jika CA kantor atau nama server tidak tersedia, buka AP yang dilindungi, pilih SSID Enterprise, lalu centang **Percayai sertifikat server pertama**. Masukkan nama pengguna dan kata sandi PEAP, lalu simpan. Nama server boleh dikosongkan atau diisi dengan nama yang dikonfirmasi oleh IT. Lakukan pendaftaran di jaringan yang dikenal karena koneksi pertama mempercayai server yang dijangkau tanpa CA independen. Outer identity tetap dapat diatur.

Firmware mencatat sidik jari SHA-256 sertifikat server yang dipakai saat autentikasi, common name subjek, dan penerbit untuk SSID tersebut. Koneksi berikutnya membutuhkan sertifikat yang sama, termasuk setelah perangkat dinyalakan ulang. Supplicant ESP-IDF 5.5.5 memasang pemeriksa TLS khusus EAP sebelum autentikasi bagian dalam. Masa berlaku, key usage, dan nama server yang diisi tetap diperiksa.

Jika panel menampilkan **Sertifikat server berubah**, hubungkan browser kembali lewat AP pemulihan. Cocokkan sidik jari pengganti dengan yang diberikan IT. Konfirmasi pemeriksaan itu, lalu pilih **Setujui sertifikat pengganti**. Perangkat memverifikasi sidik jari yang tersimpan di flash sebelum mencoba lagi. Rotasi sertifikat atau server RADIUS lain dengan sertifikat berbeda juga memicu pemeriksaan ini.

SNTP dimulai setelah station mendapat lease. Pada boot ketika RTC gagal dan belum ada sinkronisasi, PEAP memerlukan jam yang valid sebelum terhubung. Gunakan jaringan Personal atau hotspot dengan internet untuk mendapatkan sinkronisasi NTP awal, lalu pindah ke Enterprise.
