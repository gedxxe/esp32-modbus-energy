# Wi-Fi Enterprise

[Bahasa Inggris](../ENTERPRISE_WIFI.md) · **Bahasa Indonesia**

## Pengaturan

1. Masuk ke AP lokal Energy Station. Buka **Perangkat & arsip → Wi-Fi**, lalu pilih **Client + AP recovery** atau **AP + client**.
2. Pindai atau masukkan SSID, pilih **Enterprise**, lalu isi akun dan nama DNS RADIUS yang tepat dari IT. Gunakan outer identity otomatis kecuali IT memberi nilai tersendiri. Unggah CA privat melalui pengaturan lanjutan bila diperlukan.
3. Atur jam DS3231 sebelum menghubungkan station. Simpan dan tunggu delapan detik untuk pergantian koneksi. Panel menampilkan tahapan autentikasi dan DHCP. Lihat IP aktif pada halaman OLED **WI-FI / LORA**.
4. Status online membutuhkan event GOT_IP baru yang cocok. Periksa lease dan akses dashboard dari IP baru, lalu ulangi setelah router terputus. Ikuti [validasi](VALIDATION.md) untuk penerimaan hardware.

## Koneksi dan penyimpanan

Heltec memakai PEAP dengan EAP-MSCHAPv2 dan memeriksa rantai sertifikat RADIUS, masa berlaku, penggunaan kunci, serta nama DNS server yang dikonfigurasi. SDK memakai bundle CA publik secara bawaan. Untuk PKI privat, sediakan CA dalam format PEM. Ukur sisa RAM internal Heltec saat handshake.

Kirim kredensial baru melalui AP lokal yang dilindungi WPA2. Login tersimpan yang tidak berubah dapat dicoba ulang melalui kedua antarmuka lokal. Status HTTP tidak memuat kredensial. NVS standar menyimpannya tanpa enkripsi.
