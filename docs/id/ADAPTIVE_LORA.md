# Dependensi build Adaptive-LoRa

[Bahasa Inggris](../ADAPTIVE_LORA.md) · **Bahasa Indonesia**

Build firmware Heltec mengompilasi sejumlah modul Adaptive-LoRa 0.2.0-alpha.4 untuk wire v7 terautentikasi dan jadwal versi 2. [Catatan asal salinan](../../firmware/lib/AdaptiveLoRa/PROVENANCE.md) mencatat revisi sumber dan hash setiap berkas. Kode sumber disalin apa adanya agar stasiun dan gateway upstream dapat dibangun dari implementasi protokol dan radio yang sama.

Lingkungan `heltec_v3` mendefinisikan `ADAPTIVE_LORA_MULTICLIENT=1`, `ADAPTIVE_LORA_LINK_ADAPTATION=1`, `ADAPTIVE_LORA_ROTATING=1`, `ADAPTIVE_LORA_REGISTERED_CLIENTS=128`, dan `ADAPTIVE_LORA_SECURE=1`. Pemeriksaan saat kompilasi memastikan versi wire, versi jadwal, dan ukuran payload uji 32 byte. Dashboard tetap menyediakan [Energy Station wire v1](LORA.md) sebagai satu-satunya pilihan.

[Konfigurasi PHY upstream](../../firmware/lib/AdaptiveLoRa/include/radio_config.h) menetapkan frekuensi sementara 915,0 MHz, lebar kanal 125 kHz, SF9 untuk kontrol, SF7 sampai SF10 untuk data, coding rate 4/5, preamble delapan simbol, sync word `0x12`, dan target daya pancar 22 dBm. Konfigurasi upstream untuk klien dan gateway harus diubah sebelum digunakan di lapangan di Indonesia, tempat rencana frekuensi AS923 menggunakan pita 920 sampai 923 MHz.

## Catatan di stasiun

Tiga catatan kecil menyiapkan stasiun untuk client Adaptive-LoRa. Ketiganya didefinisikan dan diuji di [`adaptive_lora_store.h`](../../firmware/include/adaptive_lora_store.h), dan firmware belum memakainya.

**Pilihan stack.** Dua bank NVS, `lstk_a` dan `lstk_b` di namespace `fort`, menyimpan stack LoRa yang dipilih, kebijakan telemetry dan interval telemetry, masing-masing dengan penghitung generasi dan checksum. Bank valid yang paling baru dipakai. Jika belum ada catatan, stasiun tetap memakai Energy Station wire v1. Jika catatan ada tetapi tidak satu pun dapat dibaca, stasiun juga tetap memakai wire v1 dan melaporkan kerusakannya, sehingga catatan yang rusak tidak pernah memindahkan radio ke Adaptive-LoRa secara tidak sengaja.

| Kolom | Nilai | Bawaan |
| --- | --- | --- |
| Stack | wire v1, Adaptive-LoRa v7 | wire v1 |
| Kebijakan telemetry | mati, hanya saat HTTPS offline, selalu | hanya saat HTTPS offline |
| Interval telemetry | 10 sampai 1440 menit | 10 menit |

**Credential client.** Pemilik jaringan menjalankan `tools/secure_provision.py` dari upstream tanpa `--bin`, di direktori privat di luar checkout mana pun. Alat itu menulis satu `gateway-<id>.csv` dan satu `client-<id>.csv` untuk setiap stasiun. Stasiun hanya menerima file client miliknya sendiri. Parser mewajibkan lima baris persis seperti yang ditulis generator, dengan akhir baris LF atau CRLF, lalu mendekode dua blob yang nantinya disimpan stasiun dengan nama NVS upstream, `alora_v7cfg/device` dan `alora_sec/v7`. Parser memeriksa checksum blob device, skema, peran client, ID dan interval, lalu header catatan v7, kecocokan ID, keanggotaan registry, generasi yang tidak nol, penanda public key tanpa kompresi dan pair key yang tidak nol. Dengan demikian network, gateway dan node ID selalu berasal dari credential dan tidak mungkin bertentangan dengannya.

File gateway ditolak dengan `gateway_credential_refused`, walaupun ukurannya melebihi batas file client 1 KiB, karena isinya adalah kunci penanda tangan jaringan dan kunci semua client. Simpan file gateway hanya di gateway dan di penyimpanan offline yang terlindungi. Stasiun menampilkan `tag` pendek yang diturunkan dari generasi credential agar dua orang dapat memastikan bahwa mereka memegang generasi yang sama. Tag ini hanya penanda, bukan rahasia dan bukan checksum kunci. Semua pemeriksaan ini berjalan sebelum ada data yang ditulis. Saat runtime, `NvsConfigStore` dan `SecureLink` upstream yang tidak diubah tetap menjadi penentu apakah credential dapat dipakai.

**Cursor pengiriman.** Catatan 24 byte mengingat catatan durable terakhir yang diterima link Adaptive-LoRa, terpisah untuk checkpoint power dan rekaman gas per jam. Catatan ini menyimpan stream, hari, slot atau jam, nomor urut dan identitas credential, yaitu gabungan network, gateway dan node ID dengan generasinya. Cursor yang ditulis dengan credential lain diabaikan, sehingga credential baru memulai riwayat pengirimannya dari awal. Website menghapus duplikat event durable yang dikirim ulang berdasarkan `device_id` dan `event_id`, sehingga pengulangan tersebut aman.
