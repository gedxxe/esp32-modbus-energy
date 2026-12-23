# Alokasi memori firmware Client

[English](../MEMORY.md) · **Bahasa Indonesia**

Heltec V3.4 tidak punya RAM eksternal. Semua yang dikerjakan stasiun pada saat bersamaan harus muat di RAM 512 KiB di dalam ESP32-S3: kode program, cache, data meter, halaman web, Wi-Fi, dan upload terenkripsi. Halaman ini menunjukkan bagian mana memakai berapa, di core mana, dan apa yang mencegah semuanya kehabisan memori bersama-sama. [Referensi teknis](REFERENCE.md#heap-admission) · [Log validasi](VALIDATION.md)

Ukuran di gambar memakai notasi ilmiah, 1.23 × 10<sup>4</sup> B = 12 300 byte. Tabel memuat byte persisnya. Kolom terakhir menyebut asal angka:

| Asal angka | Arti |
| --- | --- |
| firmware hasil link | Ukuran objek di firmware hasil link |
| kode sumber | Konstanta di kode sumber atau SDK yang dipin |
| lapangan, board uji | Diukur di board |
| komputer | Diukur di komputer dengan sumber SDK dan pengelola heap-nya |
| hitungan, perkiraan | Belum diukur. Masih perlu pemeriksaan di board |

## Peta alamat

<p align="center"><img src="../assets/memory-map.svg" alt="Peta alamat RAM internal dengan kode program, data statis, empat area heap, dan cache sesuai skala." width="920"></p>

<!-- memory:areas -->

| Area | Byte | Catatan |
| --- | ---: | --- |
| Kode program di RAM | 73 984 | kode yang harus tetap jalan saat flash sibuk |
| Data statis | 113 210 | `.data` dan `.bss` |
| Area heap 1, RAM utama | 228 304 | area terbesar |
| Area heap 2, bekas area boot ROM | 26 864 |  |
| Area heap 3, SRAM terpisah | 32 768 |  |
| Area heap 4, RAM cepat RTC | 8 152 | tanpa DMA |
| RAM lambat RTC, terpakai | 68 | bertahan saat restart: jalur kirim, data boot sebelumnya, dan waktu NTP |
| Cache | 49 152 | 16 KiB instruksi, 32 KiB data |

<!-- /memory -->

Heap terdiri dari empat area terpisah. Satu alokasi harus muat di salah satu area, jadi jumlah byte bebas tidak menunjukkan apakah blok besar tersedia. Karena itu firmware memeriksa heap bebas dan blok bebas terbesar.

## Kegunaan setiap blok

<p align="center"><img src="../assets/memory-blocks.svg" alt="Blok RAM internal dengan luas sebanding ukurannya, dikelompokkan menurut core 0, core 1, kedua core, SDK, kode, heap tanpa pemilik terukur, dan heap bebas." width="920"></p>

Blok putih berarsir adalah heap yang terpakai tetapi pemiliknya belum terukur. Driver Wi-Fi berupa library tertutup dan tidak melaporkan alokasinya. Sisa ini sengaja ditampilkan.

### Data statis

Objek ini ada sejak boot sampai restart. Data statis yang tidak tercantum adalah objek di bawah 1 KB, library C, dan SDK.

<!-- memory:static -->

| Blok | Byte | Core | Dipakai untuk | Asal angka |
| --- | ---: | --- | --- | --- |
| Meter readers, two | 11 712 | 1 | Status Modbus untuk polling biasa dan konsol diagnostik | firmware hasil link |
| Meter registry | 8 448 | 1 | Meter tersimpan beserta alamat, profil, dan rasio | firmware hasil link |
| Meter discovery view | 5 856 | 0 dan 1 | Hasil pencarian meter, ditulis core 1 dan dibaca dashboard dengan lock | firmware hasil link |
| Live station state | 3 280 | 1 | Bacaan, catatan harian, dan status penyimpanan | firmware hasil link |
| State copy for the page | 3 280 | 0 | Satu salinan konsisten untuk layar dan dashboard | firmware hasil link |
| Command copies, two | 2 680 | 0 dan 1 | Perintah yang dikerjakan core 1 dan pemeriksaan kredensial di core 0 | firmware hasil link |
| Web server | 2 508 | 0 | Parser permintaan dan buffer kirim | firmware hasil link |
| UART history | 2 388 | 0 dan 1 | Frame meter terakhir dan satu rekaman mentah, ditulis core 1 dan disalin per entri untuk halaman | firmware hasil link |
| Network settings | 2 388 | 1 | Dua catatan Wi-Fi tersimpan | firmware hasil link |
| Website certificate | 2 049 | 0 | Root CA privat website | firmware hasil link |
| USB Wi-Fi login entry | 1 140 | 0 | Login enterprise yang diketik lewat USB | firmware hasil link |
| Meter bus | 1 140 | 1 | Transport RS485 | firmware hasil link |

<!-- /memory -->

## Core 0 dan core 1

<p align="center"><img src="../assets/memory-cores.svg" alt="Task core 0 dan core 1 dengan prioritas dan ukuran stack, serta antrean dan blok bersama di antaranya." width="920"></p>

Core 1 memegang bus meter dan semua penulisan catatan. Core 0 memegang jaringan, dashboard, dan layar. Upload atau halaman yang lambat jadi tidak bisa menunda pembacaan meter. Kedua core tidak pernah berbagi pointer ke data yang berubah. Keduanya bertukar salinan lewat antrean, atau memakai lock untuk hasil pencarian meter dan riwayat UART.

### Stack task

<!-- memory:tasks -->

| Blok | Byte | Core | Dipakai untuk | Asal angka |
| --- | ---: | --- | --- | --- |
| loopTask | 16 384 | 0 | Dashboard, layar, kontrol Wi-Fi | kode sumber |
| meter-acquisition | 13 312 | 1 | Membaca meter, menulis catatan ke flash | kode sumber |
| iot-https-uplink | 13 312 | 0 | Upload HTTPS dan pengulangannya | kode sumber |
| esp_timer | 8 704 | 0 | Callback timer | kode sumber |
| wifi | 6 656 | 0 | Driver Wi-Fi | kode sumber |
| sys_evt | 4 608 | 0 | Event Wi-Fi dan IP | kode sumber |
| tcpip | 4 608 | 0 | Stack TCP/IP | kode sumber |
| arduino_events | 4 096 | 0 | Penangan event framework | kode sumber |
| Tmr Svc | 3 120 | 0 dan 1 | Timer perangkat lunak FreeRTOS | kode sumber |
| ipc0 | 2 048 | 0 | Panggilan core 1 ke core 0 | kode sumber |
| ipc1 | 2 048 | 1 | Panggilan core 0 ke core 1 | kode sumber |
| idle0 | 1 024 | 0 | Task idle dan watchdog | kode sumber |
| idle1 | 1 024 | 1 | Task idle | kode sumber |

<!-- /memory -->

Audit stack (`tools/check_stack.py`) berjalan pada setiap build firmware dan gagal jika cadangan sebuah task terlalu kecil.

### Antrean dan blok heap tetap

<!-- memory:queues -->

| Blok | Byte | Core | Dipakai untuk | Asal angka |
| --- | ---: | --- | --- | --- |
| Commands to the meter | 5 360 | 0 dan 1 | Empat perintah, core 0 ke core 1 | firmware hasil link |
| State snapshot | 3 280 | 0 dan 1 | Status stasiun terbaru, core 1 ke core 0 | firmware hasil link |
| Diagnostic input | 1 600 | 0 dan 1 | Langkah konsol, core 0 ke core 1 | kode sumber |
| Upload records | 1 088 | 0 | Bacaan untuk task upload | kode sumber |
| Network settings update | 1 004 | 0 dan 1 | Perubahan setelan Wi-Fi, core 0 ke core 1 | firmware hasil link |
| Network events, 16 slots | 704 | 0 | Driver Wi-Fi ke task dashboard | firmware hasil link |
| Upload status | 592 | 0 | Status upload untuk dashboard | firmware hasil link |

<!-- /memory -->

<!-- memory:heap -->

| Blok | Byte | Core | Dipakai untuk | Asal angka |
| --- | ---: | --- | --- | --- |
| Wi-Fi buffers, fixed | 25 600 | SDK | 8 buffer terima dan 8 buffer kirim milik driver | kode sumber |
| Screen buffer | 1 024 | 0 | 128 x 64 piksel | kode sumber |

<!-- /memory -->

### Hanya saat fungsinya dipakai

<!-- memory:optional -->

| Blok | Byte | Core | Dipakai untuk | Asal angka |
| --- | ---: | --- | --- | --- |
| Adaptive-LoRa runtime | 32 368 | 0 | Hanya selama giliran LoRa. Upload lewat Wi-Fi berhenti sementara | firmware hasil link |
| Diagnostic log and its copy | 16 385 | 0 dan 1 | Perintah diagnostik pertama sampai restart berikutnya | kode sumber |
| Adaptive-LoRa stack | 12 288 | 0 | Hanya selama giliran LoRa | kode sumber |
| Enterprise Wi-Fi login state | 10 000 | 0 | Selama Wi-Fi enterprise dipakai, termasuk task wpa2T | board uji |
| LoRa v1 stack | 8 192 | 0 | Hanya jika wire v1 dipilih dan aktif | kode sumber |
| Wi-Fi login certificate | 4 097 | 0 | Login pertama dengan CA yang diunggah sampai restart berikutnya | kode sumber |

<!-- /memory -->

## Pemakai sementara dan batasnya

<p align="center"><img src="../assets/memory-overlap.svg" alt="Batang upload, halaman, buffer terima, dan login Wi-Fi di atas heap saat diam, dibandingkan dengan heap bebas." width="920"></p>

Upload, halaman dashboard, dan scan Wi-Fi masing-masing butuh sebagian besar heap untuk waktu singkat. Ketiganya meminta izin ke `heap_gate.h` lebih dulu. [Izin pemakaian heap](REFERENCE.md#heap-admission) memuat batasnya. Tiga aturannya:

1. Upload dan halaman berjalan bersama hanya jika heap cukup untuk keduanya dan cadangan. Jika tidak, keduanya bergiliran. Di Wi-Fi enterprise keduanya selalu bergiliran.
2. Upload yang ditolak tidak mengirim apa pun dan tidak dihitung sebagai gangguan jaringan. Catatannya tetap di flash dan dicoba lagi setelah dua detik.
3. Setelah sepuluh menit terus ditolak, stasiun dengan root CA privat mencoba sekali per menit dengan cadangan yang lebih kecil.

Login ke Wi-Fi enterprise tidak bisa meminta izin dulu karena access point yang memulainya. Batang terakhir menunjukkan kasus itu. Menurut hitungan batang itu masih muat, tetapi sisanya tipis. Board uji di bawah memiliki heap diam lebih besar dari hitungan, tetapi login baru selama upload belum diukur. Karena itu stasiun dengan Wi-Fi enterprise masih perlu pemeriksaan board nomor 23.

### Satu sesi HTTPS

<p align="center"><img src="../assets/memory-tls.svg" alt="Pemakaian heap satu sesi HTTPS menurut tahapnya untuk rantai sertifikat RSA-2048 dan RSA-4096." width="920"></p>

Rantai sertifikat server menentukan puncaknya. Permintaan tunggal terbesar adalah 4 770 byte dengan jawaban pendek dan 16 458 byte jika jawaban mengisi satu record 16 KB.

| Rantai sertifikat | Puncak, jawaban pendek | Sesi terbuka | Puncak, jawaban 16 000 byte |
| --- | ---: | ---: | ---: |
| Privat, EC P-256 | 13 524 | 6 252 | 23 612 |
| Privat, RSA-2048 | 15 236 | 7 956 | 25 328 |
| Privat, root RSA-4096 dan server RSA-2048 | 19 920 | 9 336 | 26 696 |
| Privat, RSA-4096 | 20 688 | 10 132 | 27 504 |
| Publik, RSA | 22 728 | 9 420 | 26 776 |
| Publik, ECDSA | 21 052 | 7 976 | 25 336 |

Angka ini dari komputer dan hanya mencakup library TLS. HTTP client menambah sekitar 2 300 byte.

## Diukur di board uji, 23 Desember 2026

Image 4.2.0-rc.13, dua Heltec V3.4 cadangan tanpa DS3231 dan tanpa meter RS485. Nilai dibaca dari baris `[Heap]`, `[HeapUse]`, dan `[HTTPS]`. Gambar dan tabel di atas tetap memakai nilai hitungan, karena satu pengujian di meja tanpa meter tidak menggantikannya. Rinciannya ada di [log validasi](VALIDATION.md#2026-12-23--client-420-rc13-di-papan-uji).

| Keadaan | Heap bebas | Bebas terendah | Blok terbesar | RAM utama, terendah | RAM utama, terbesar |
| --- | ---: | ---: | ---: | ---: | ---: |
| Diam, Wi-Fi enterprise, penyimpanan kosong | 104 020 | | 51 188 | | |
| Upload, Wi-Fi enterprise, penyimpanan kosong | | 82 968 | | 43 188 | |
| Upload antrean rc.12, satu klien access point | 83 640 hingga 98 456 | 75 816 | | 36 036 | |
| Giliran LoRa, satu klien access point | 54 348 hingga 54 724 | 35 708 | 31 732 | 284 | 13 812 |

Rentang heap diam hasil hitungan adalah 93 300 hingga 101 200 byte. Tidak ada kegagalan memori dan tidak ada restart yang tidak direncanakan. Dalam giliran LoRa, RAM utama turun ke 284 byte bebas, kemungkinan besar saat login 802.1X, dan permintaan berikutnya diambil dari SRAM terpisah. Heap bebas terendah di semua area adalah 35 708 byte dan tidak ada alokasi yang gagal. Login disimpulkan dari waktu dan ukuran, karena tidak ada baris serial yang menyebut alokasinya. Sel kosong berarti pengujian tidak memberi nilai untuk keadaan itu.

## Membaca heap di stasiun

Konsol serial mencetak baris berikut:

- `[HeapBoot]` sekali untuk tiap tahap start: heap bebas dan byte yang diambil tahap itu. Baris ini menunjukkan berapa bagian blok berarsir di Fig. 2 yang dipakai Wi-Fi, penyimpanan, dan rute web.
- `[Heap]` sekali per menit: heap bebas, nilai terendah sejak boot, blok terbesar, dan angka yang sama untuk RAM utama. Di sini RAM utama berarti area heap 1 dan 2 bersama-sama. `main_min=0` bukan gangguan, karena permintaan berikutnya diambil dari area 3 dan 4. Angka yang perlu diperhatikan adalah `min`.
- `[HeapUse] https` dan `[HeapUse] page`: heap bebas dan blok terbesar sebelum dan sesudah permintaan terakhir, serta nilai terendah selama permintaan itu.
- `[HeapTLS]`: satu baris untuk setiap sesi yang nilai terendahnya di bawah 16 KB.

SDK menjumlahkan nilai terendah tiap area heap meskipun terjadi pada waktu berbeda. Jadi nilai terendah itu adalah batas bawah heap bebas yang sebenarnya.

Jangan membuka halaman status saat mengukur heap diam. Halaman itu sendiri memakai heap.

## Menjaga halaman ini tetap benar

`docs/memory/budget.json` memuat blok, `docs/memory/measured.json` memuat ukuran build terakhir yang diukur, dan `docs/memory/tls-session.json` memuat kurva sesi. `tools/generate_docs.py` menggambar dan mengisi tabel. Skrip berhenti jika stack, antrean, atau batas di kode sumber tidak lagi cocok dengan berkas itu. Setelah data statis berubah, jalankan:

```sh
python tools/memory_docs.py measure firmware/.pio/build/heltec_v3/firmware.elf firmware/.pio/build/heltec_v3/firmware.map
python tools/generate_docs.py
```
