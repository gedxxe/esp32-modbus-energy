# LoRa uplink bawaan

[Bahasa Inggris](../LORA.md) · **Bahasa Indonesia**

Pasang antena yang cocok dengan frekuensi operasi ke U.FL LoRa sebelum mengaktifkan radio. LoRa berawal nonaktif. SX1262 Heltec varian high-band bekerja pada 863–928 MHz dengan nilai awal **915,000 MHz**. DIO2 mengendalikan sakelar RF dan DIO3 mencatu TCXO 1,8 V. [Jalur radio bawaan](../assets/wiring-lora.svg)

[Dependensi build Adaptive-LoRa](ADAPTIVE_LORA.md) menjelaskan salinan sumber wire v7 dan pemeriksaannya saat kompilasi.

## Pengaturan melalui website ESP32

1. Buka **Perangkat & arsip → LoRa uplink** dari dashboard lokal. Atur ID Node dan Gateway yang berbeda, Network ID, kunci bersama, dan parameter radio. Cocokkan nilainya di gateway. ID node terpisah dari MAC pabrik dan slave ID Modbus.
2. Simpan pengaturan dan aktifkan radio. Nilai aktif pada panel berasal dari firmware. Pair dan Sample menggunakan konfigurasi tersimpan. State listening menunjukkan driver siap. Pairing membutuhkan ACK terautentikasi untuk sesi aktif.
3. Periksa sampel yang sesuai di penerima. LoRa memakai [format dan autentikasi Energy Station v1](LORA_PROTOCOL.md). Gateway LoRaWAN atau penerima yang menjalankan protokol lain membutuhkan firmware yang kompatibel dengan kontrak tersebut.

Energy Station wire v1 adalah satu-satunya protokol LoRa yang aktif. [Payload aplikasi LoRa v1](LORA_APP_PAYLOAD.md) menetapkan format data meter untuk integrasi Adaptive-LoRa mendatang.

## Half duplex dan arsip offline

Dashboard diakses melalui Wi-Fi. LoRa mengirim telemetri dan checkpoint yang diminta dari task radionya sendiri di core 0. Core 1 menangani akses meter dan arsip. CAD, batas airtime bersama, timeout ACK, dan retry dapat menunda pengiriman. Checkpoint tetap tercatat secara offline, dan gateway dapat meminta tanggal yang tersedia. Baca [topologi penerima bersama](LORA_PTMP.md) sebelum memasang beberapa node.

## Pemeriksaan lapangan

Cocokkan kanal serta modulasi kedua sisi. Periksa ACK HELLO yang valid, lalu cocokkan sampel di gateway dengan ID node, profil meter, dan timestamp. Periksa ACK, RSSI/SNR, retry, CRC, serta counter autentikasi secara terpisah. Jalankan bersama pengujian Wi-Fi AP dan station untuk memeriksa kerja kedua radio pada board target.
