# Client Adaptive-LoRa v7

[Bahasa Inggris](../ADAPTIVE_LORA.md) · **Bahasa Indonesia**

Stasiun dapat mengirim rekamannya lewat protokol terjadwal Adaptive-LoRa sebagai pengganti Energy Station wire v1. Adaptive-LoRa adalah protokol riset berbasis slot waktu: gateway memancarkan beacon bertanda tangan, setiap client meminta slot, gateway memberikannya, client mengirim DATA terenkripsi, lalu bitmap bertanda tangan mengonfirmasi apa yang diterima. Halaman ini menjelaskan cara menyiapkan stasiun, apa yang dikirim, dan cara membaca statusnya. Sisi gateway berada di repositori Adaptive-LoRa yang terpisah.

## Posisinya di firmware

Hanya satu protokol yang dapat memegang SX1262. Stasiun memilih pemiliknya sekali saat boot dari catatan protokol yang tersimpan. Jika Adaptive-LoRa dipilih, service wire v1 menerima pengaturannya dengan radio dimatikan sehingga tidak pernah menyentuh SPI, dan task core 0 bernama `adaptive-lora` menjalankan objek client upstream yang tidak diubah. Jika wire v1 dipilih, task Adaptive tidak dibuat sama sekali.

| Bagian | Core | Tanggung jawab |
| --- | --- | --- |
| `adaptive_lora_link.cpp` | 0 | SX1262, interrupt DIO1, pelacakan beacon, timing slot, tanda tangan dan enkripsi melalui `RadioDriver`, `SecureLink` dan `MulticlientLink` dari upstream |
| Bagian Adaptive di `main.cpp` | 1 | Catatan protokol, penyimpanan credential, pembacaan arsip, pemilihan rekaman, cursor pengiriman |
| `adaptive_lora_sender.h` | 1 | Aturan penawaran, pengulangan dan penghentian, diuji secara native |
| `adaptive_lora_web.cpp` | 0 | Route dashboard dan objek status `adaptiveLora` |

Core 0 tidak pernah membuka NVS. Core 1 membaca credential sekali saat boot, memvalidasinya, lalu menyerahkan salinannya ke task radio. Di sana adapter penyimpanan di memori menyajikannya ke loader `NvsConfigStore` dan `SecureLink` dari upstream, yang tetap menjadi penentu apakah credential dapat dipakai. Task radio berjalan pada prioritas 5 agar handshake HTTPS dan pekerjaan dashboard di core 0 tidak menunda slot, dan task ini memberi giliran setiap milidetik. Waktu selesai interrupt dicatat oleh driver upstream, sehingga periode polling ini tidak menggeser timing slot.

## Menyiapkan stasiun

1. Di komputer tepercaya, jalankan `tools/secure_provision.py` dari repositori Adaptive-LoRa tanpa `--bin`, di direktori privat baru di luar checkout mana pun, misalnya `python tools/secure_provision.py --out PRIVATE_DIR --clients 4`. Alat itu menulis `gateway-1.csv` dan satu `client-<id>.csv` per stasiun. Dengan gateway 1, client ID dimulai dari 2.
2. Provisi gateway dengan `gateway-1.csv` mengikuti prosedur Adaptive-LoRa. Jangan pernah menyalin file itu ke stasiun. Isinya kunci penanda tangan jaringan dan semua kunci client, dan stasiun menolaknya dengan `gateway_credential_refused`.
3. Buka dashboard stasiun, masuk ke **Adaptive-LoRa v7**, pilih `client-<id>.csv` milik stasiun tersebut lalu tekan **Simpan credential**. Dashboard kemudian menampilkan network, gateway dan node ID serta tag pendek. Bandingkan tag dengan stasiun lain dari generasi yang sama bila perlu memastikan keduanya berasal dari satu kali pembuatan.
4. Pilih **Adaptive-LoRa v7** sebagai protokol, pilih opsi kWh live dan tekan **Simpan protokol**. Pilih **Restart perangkat** di **Penyimpanan dan restart** atau tekan RST. Panel Adaptive-LoRa menampilkan protokol yang aktif setelah restart. Untuk menggunakan kembali kontrol radio Energy Station v1, simpan **Energy Station v1** lalu restart.
5. Setelah reset, fase link berubah dari **Mencari beacon gateway** menjadi **Tersinkron dengan gateway** begitu gateway berjalan dan berada dalam jangkauan. Checkpoint dan rekaman gas per jam kemudian dikirim dari arsip ke gateway.

Simpan tabel yang memetakan setiap client ID ke `device_id`, `meter_id` dan `meter_profile` website milik stasiun tersebut. Gateway memerlukannya untuk meneruskan rekaman ke website. Lihat [Menghubungkan stasiun ke website](WEBSITE_CONNECTION.md).

## Apa yang dikirim stasiun

Setiap slot DATA LoRa membawa satu [payload aplikasi v1](LORA_APP_PAYLOAD.md) berukuran paling besar 32 byte, yaitu batas per client pada build upstream.

- **Mode power** mengirim setiap checkpoint yang terekam setelah cursor pengiriman, mulai dari yang tertua, dalam jendela 30 hari yang sama dengan uploader HTTPS.
- **Mode gas** mengirim setiap rekaman gas per jam setelah cursor, dalam masa simpan gas 62 hari.
- **kWh live** pada mode power bersifat opsional. Bawaannya hanya dikirim saat HTTPS offline, yaitu tidak ada heartbeat terautentikasi yang diterima dalam 180 detik. Rekaman durable selalu didahulukan.

Rekaman durable tetap dalam proses sampai bitmap bertanda tangan dari gateway menandainya diterima. Baru setelah itu stasiun menulis cursor pengiriman dengan penulisan LittleFS dua bank yang diverifikasi. Hasil missing atau unknown membuat byte yang sama ditawarkan lagi setelah 15 detik, sehingga rekaman tidak pernah terlewat karena hasil radio. Tiga penolakan `NOT_ADMITTED` berturut-turut menghentikan pengiriman dengan `payload_not_admitted`, yang berarti build gateway mengumumkan budget payload lebih kecil dari yang diharapkan stasiun. kWh live adalah snapshot dan dibuang alih-alih diulang.

Rekaman yang diterima berarti callback penerima di gateway sudah mengambilnya. Hal itu belum membuktikan website sudah menyimpannya, sehingga gateway harus menyimpan dan meneruskan rekaman secara idempoten. JSON checkpoint dan gas per jam yang dibangun dari payload identik byte demi byte dengan body HTTPS milik stasiun, sehingga rekaman yang sampai ke website lewat kedua jalur tetap tersimpan satu kali. Event ID kWh live berbeda menurut jalurnya: boot ID LoRa memiliki bit teratas bernilai 1 dan boot ID HTTPS bernilai 0.

## Membaca status

`/api/status` melaporkan `adaptiveLora`. Kolom yang paling berguna tercantum di bawah.

| Kolom | Arti |
| --- | --- |
| `activeStack`, `storedStack`, `rebootRequired` | Protokol yang sedang dipakai, protokol setelah reset berikutnya, dan apakah keduanya berbeda |
| `credential.stored`, `credential.error` | Apakah credential client yang valid tersimpan, dan alasannya jika tidak |
| `link.phase` | `off`, `config_error`, `radio_error`, `searching`, `online` atau `stale` |
| `link.error` | Error loader upstream, misalnya `security_invalid_record` |
| `link.gatewayAgeMs`, `link.rssi`, `link.snr`, `link.dataSf` | Umur dan kualitas frame gateway terakhir serta spreading factor DATA saat ini |
| `delivery.stream`, `delivery.cursorDay`, `delivery.cursorIndex` | Arsip yang dikirim dan rekaman terakhir yang dikonfirmasi |
| `delivery.offered`, `accepted`, `retried` | Penghitung penawaran sejak boot |
| `delivery.error` | `archive_read_retry`, `archive_corrupt_needs_review`, `archive_window_exceeded`, `payload_not_admitted` dan sejenisnya |
| `link.stackFreeMin` | Sisa stack terendah task radio dalam byte |

## Pengaturan radio yang tetap

[Konfigurasi PHY upstream](../../firmware/lib/AdaptiveLoRa/include/radio_config.h) menetapkan 915,0 MHz, bandwidth 125 kHz, kontrol SF9, data SF7 sampai SF10, coding rate 4/5, preamble delapan simbol, sync word `0x12` dan daya pancar yang diminta 22 dBm. Pada 2 Desember 2026 pemilik proyek memutuskan untuk tetap memakai 915,0 MHz pada integrasi ini. Frekuensi lain adalah perubahan upstream yang harus dibangun ke gateway dan semua stasiun bersamaan. Dashboard stasiun menampilkan nilai ini tetapi tidak dapat mengubahnya.

## Dependensi build

Firmware mengompilasi 36 file dari Adaptive-LoRa 0.2.0-alpha.4 (`e6181be`) tanpa perubahan, dari [snapshot vendor](../../firmware/lib/AdaptiveLoRa/PROVENANCE.md). Environment `heltec_v3` mendefinisikan `ADAPTIVE_LORA_MULTICLIENT=1`, `ADAPTIVE_LORA_LINK_ADAPTATION=1`, `ADAPTIVE_LORA_ROTATING=1`, `ADAPTIVE_LORA_REGISTERED_CLIENTS=128` dan `ADAPTIVE_LORA_SECURE=1`. `adaptive_lora_link.cpp` memastikan wire version 7, schedule version 2, dan batas payload upstream 32 byte sama dengan `PAYLOAD_CEILING` milik stasiun. `tools/check_adaptive_lora.py` memverifikasi setiap byte vendor di CI.

## Batas bukti saat ini

Semua hasil berasal dari host test dan build firmware. Belum ada pertukaran RF antara firmware ini dan gateway Adaptive-LoRa fisik yang tercatat, dan penerusan dari gateway ke website adalah langkah terpisah di repositori Adaptive-LoRa. NVS bawaan tidak terenkripsi, sehingga siapa pun yang memiliki akses fisik ke flash dapat membaca kunci client, sama seperti credential lain di board ini.

## Catatan di stasiun

Tiga catatan kecil menyiapkan stasiun untuk client Adaptive-LoRa. Ketiganya didefinisikan dan diuji di [`adaptive_lora_store.h`](../../firmware/include/adaptive_lora_store.h), dan runtime di atas memakainya.

**Pilihan stack.** Dua bank NVS, `lstk_a` dan `lstk_b` di namespace `fort`, menyimpan stack LoRa yang dipilih, kebijakan telemetry dan interval telemetry, masing-masing dengan penghitung generasi dan checksum. Bank valid yang paling baru dipakai. Jika belum ada catatan, stasiun tetap memakai Energy Station wire v1. Jika catatan ada tetapi tidak satu pun dapat dibaca, stasiun juga tetap memakai wire v1 dan melaporkan kerusakannya, sehingga catatan yang rusak tidak pernah memindahkan radio ke Adaptive-LoRa secara tidak sengaja.

| Kolom | Nilai | Bawaan |
| --- | --- | --- |
| Stack | wire v1, Adaptive-LoRa v7 | wire v1 |
| Kebijakan telemetry | mati, hanya saat HTTPS offline, selalu | hanya saat HTTPS offline |
| Interval telemetry | 10 sampai 1440 menit | 10 menit |

**Credential client.** Pemilik jaringan menjalankan `tools/secure_provision.py` dari upstream tanpa `--bin`, di direktori privat di luar checkout mana pun. Alat itu menulis satu `gateway-<id>.csv` dan satu `client-<id>.csv` untuk setiap stasiun. Stasiun hanya menerima file client miliknya sendiri. Parser mewajibkan lima baris persis seperti yang ditulis generator, dengan akhir baris LF atau CRLF, lalu mendekode dua blob yang nantinya disimpan stasiun dengan nama NVS upstream, `alora_v7cfg/device` dan `alora_sec/v7`. Parser memeriksa checksum blob device, skema, peran client, ID dan interval, lalu header catatan v7, kecocokan ID, keanggotaan registry, generasi yang tidak nol, penanda public key tanpa kompresi dan pair key yang tidak nol. Dengan demikian network, gateway dan node ID selalu berasal dari credential dan tidak mungkin bertentangan dengannya.

File gateway ditolak dengan `gateway_credential_refused`, walaupun ukurannya melebihi batas file client 1 KiB, karena isinya adalah kunci penanda tangan jaringan dan kunci semua client. Simpan file gateway hanya di gateway dan di penyimpanan offline yang terlindungi. Stasiun menampilkan `tag` pendek yang diturunkan dari generasi credential agar dua orang dapat memastikan bahwa mereka memegang generasi yang sama. Tag ini hanya penanda, bukan rahasia dan bukan checksum kunci. Semua pemeriksaan ini berjalan sebelum ada data yang ditulis. Saat runtime, `NvsConfigStore` dan `SecureLink` upstream yang tidak diubah tetap menjadi penentu apakah credential dapat dipakai.

**Cursor pengiriman.** Catatan 24 byte mengingat catatan durable terakhir yang diterima link Adaptive-LoRa, terpisah untuk checkpoint power dan rekaman gas per jam. Catatan ini menyimpan stream, hari, slot atau jam, nomor urut dan identitas credential, yaitu gabungan network, gateway dan node ID dengan generasinya. Cursor yang ditulis dengan credential lain diabaikan, sehingga credential baru memulai riwayat pengirimannya dari awal. Website menghapus duplikat event durable yang dikirim ulang berdasarkan `device_id` dan `event_id`, sehingga pengulangan tersebut aman.
