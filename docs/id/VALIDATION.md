# Validasi Heltec V3.4

[Bahasa Inggris](../VALIDATION.md) · **Bahasa Indonesia**

## Kandidat flow meter 4.1.0-rc.1

Suite native lulus pada 1 Desember 2026. Jalur ModbusMaster memutar ulang respons UNILAND 29 byte dan menghasilkan 18,212661743164 Nm³/h serta 16.094,288414001465 Nm³. Regresi mencakup CRC, panjang yang salah, buffer tujuan terlalu kecil, nilai non-finite, high pecahan, low mencapai atau melebihi 100, nol, aritmetika rollover, jeda retry, serta rollover milidetik. Bank mode memulihkan pilihan terverifikasi setelah gagal simpan dan menolak konfigurasi rusak ketika kedua salinan tidak valid.

Kedua image Heltec berhasil dikompilasi. PlatformIO melaporkan 1.912.137 byte aplikasi dan 158.732 byte RAM statis untuk image utama. Bundle dashboard offline memakai 160.631 dari batas 163.840 byte gzip. Edge menguji simpan mode, pemulihan pengaturan listrik, kembali ke checkpoint, sampel stale, nol, skala dan pembacaan di luar batas, EN/ID, serta reduced motion dengan gzip firmware dan API simulasi. Preview desktop, ponsel, dan animasi memakai data simulasi.

Frame referensi berasal dari proyek flow mandiri sebelumnya. Pada integrasi ini masih perlu perbandingan dengan meter, uji restart untuk memastikan mode tersimpan di board, dan uji putus/sambung RS485 fisik. Lihat [panduan flow meter](FLOW_METER.md).

## Audit software 1 Desember 2026

| Pemeriksaan | Bukti |
| --- | --- |
| Wiring dan alokasi pin | Gambar Rev.3 sesuai dengan UART1 GPIO47/48, arah GPIO4, DS3231 GPIO6/7, dan PWM GPIO5. Skematik Heltec V3.2 menjadi referensi jalur bawaan target V3.4 sesuai konfirmasi pemilik. Netlist memeriksa konflik pin internal dan eksternal. |
| Firmware dan diagnostik | Keduanya berhasil dikompilasi memakai pioarduino 55.03.311, Arduino ESP32 3.3.11, dan ESP-IDF 5.5.5. Firmware utama memakai 1.908.785 dari 3.145.728 byte slot aplikasi dan 156.940 dari 327.680 byte RAM statis menurut PlatformIO. Sketch memakai 336.051 byte flash aplikasi dan 35.064 byte RAM statis. SDK terkompilasi memakai flash 8 MB, tanpa PSRAM, TLS internal, dan pengecekan tanggal sertifikat. |
| Tes native | Lulus untuk frame dan kesalahan ModbusMaster FC03, resep pada INO yang sebenarnya, waktu checkpoint, simulasi putus saat penyimpanan, pemulihan setting, adapter station/PEAP, serta aturan alamat, sesi, ACK, dan batas 863–928 MHz. Vektor HMAC Energy Station v1 lulus. |
| Dashboard dan diagram | Microsoft Edge menguji aset gzip yang ditanam ke firmware dengan API lokal tiruan, termasuk EN/ID, trace, pemulihan AP/client/dual, state dan kunci LoRa, serta kontrol pairing. Sebanyak 34 SVG dirender. Payload gzip 163.717 byte dari batas 163.840 byte. |
| Paket rilis | Tool memeriksa tabel partisi flash 8 MB beserta MD5, pemilihan app0, offset dan isi binary gabungan, integritas ZIP, serta SHA-256 setiap file. Image publik dibangun dari source bersih tanpa header IoT lokal. |

Angka PlatformIO menunjukkan alokasi statis. Catat heap bebas minimum, blok berurutan terbesar, dan margin stack saat PEAP, LoRa, dan browser berjalan bersama di Heltec.

## Penerimaan hardware

Ikuti [wiring Rev.3](WIRING.md) untuk memeriksa catu, RTC, UART, dan PWM. Pastikan log USB menampilkan `4.0.0-rc.1` dan `heltec-v3.4`. Bandingkan sampel CRC-valid dengan total pada meter. Setelah restart, cek DS3231 dan pastikan checkpoint tersimpan pada hari WIB yang tepat. Uji kegagalan mount serta prosedur pemulihan secara terpisah.

Uji AP, station, dual, dan kehilangan router. Dengan akun uji IT, periksa PEAP, pemulihan lease, penolakan tanggal/sertifikat, serta kapasitas heap internal. Uji LoRa saat dashboard terbuka. Bukti awal link mencakup ACK HELLO terautentikasi, sampel yang cocok, dan permintaan checkpoint. Ukur retry dan paket hilang sebelum memperluas pemasangan. Catu, timing UART, OLED, buzzer, RF, dan Enterprise aktif tetap perlu diuji di lapangan.
