# Dependensi build Adaptive-LoRa

[Bahasa Inggris](../ADAPTIVE_LORA.md) · **Bahasa Indonesia**

Build firmware Heltec mengompilasi sejumlah modul Adaptive-LoRa 0.2.0-alpha.4 untuk wire v7 terautentikasi dan jadwal versi 2. [Catatan asal salinan](../../firmware/lib/AdaptiveLoRa/PROVENANCE.md) mencatat revisi sumber dan hash setiap berkas. Kode sumber disalin apa adanya agar stasiun dan gateway upstream dapat dibangun dari implementasi protokol dan radio yang sama.

Lingkungan `heltec_v3` mendefinisikan `ADAPTIVE_LORA_MULTICLIENT=1`, `ADAPTIVE_LORA_LINK_ADAPTATION=1`, `ADAPTIVE_LORA_ROTATING=1`, `ADAPTIVE_LORA_REGISTERED_CLIENTS=128`, dan `ADAPTIVE_LORA_SECURE=1`. Pemeriksaan saat kompilasi memastikan versi wire, versi jadwal, dan ukuran payload uji 32 byte. Dashboard tetap menyediakan [Energy Station wire v1](LORA.md) sebagai satu-satunya pilihan.

[Konfigurasi PHY upstream](../../firmware/lib/AdaptiveLoRa/include/radio_config.h) menetapkan frekuensi sementara 915,0 MHz, lebar kanal 125 kHz, SF9 untuk kontrol, SF7 sampai SF10 untuk data, coding rate 4/5, preamble delapan simbol, sync word `0x12`, dan target daya pancar 22 dBm. Konfigurasi upstream untuk klien dan gateway harus diubah sebelum digunakan di lapangan di Indonesia, tempat rencana frekuensi AS923 menggunakan pita 920 sampai 923 MHz.
