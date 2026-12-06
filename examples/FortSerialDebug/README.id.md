# FortSerialDebug 4.2.0-rc.12

[English](README.md) · **Bahasa Indonesia**

Sketch mandiri ini memakai FortMeter dan ModbusMaster yang sama dengan firmware Heltec WiFi LoRa 32 V3.4. Sketch hanya mengirim permintaan FC03 dan menyimpan pengaturan uji di RAM. Konfigurasi produksi serta perangkat bernama disimpan melalui dasbor firmware utama.

## Pasang dan upload

Di Arduino IDE, pilih **Sketch → Include Library → Add .ZIP Library** untuk memasang `FortMeter-library-v4.2.0-rc.12.zip`, lalu buka `FortSerialDebug.ino`. Dari checkout source, Anda juga bisa menyalin seluruh folder [FortMeter](../../firmware/lib/FortMeter) ke folder `libraries` di Sketchbook. Pustaka tersebut sudah menyertakan ModbusMaster 2.0.1 dengan patch fort.1.

Gunakan Arduino ESP32 3.3.11 pada target ESP32-S3 dengan flash 8 MB dan PSRAM dinonaktifkan. Nonaktifkan **USB CDC On Boot** agar Serial memakai CP2102 bawaan. Jika memakai PlatformIO, jalankan `pio run -d examples/FortSerialDebug -t upload` dari terminal komputer di root repositori. [Instalasi dan opsi build](../../docs/id/MANUAL.md#install-fortserialdebug)

## Hubungkan RS485

Hubungkan GPIO42 ke DI, RO ke GPIO40, dan GPIO41 ke DE dan /RE yang disatukan. Modul RS485 yang kompatibel memakai 3V3 dan GND bersama Heltec. Pada Fort, sambungkan A ke 58/A dan B ke 59/B. Terminal 70/COM milik input sakelar. Default sketch memakai arah manual dengan settling 100 µs, jeda permintaan 200 ms, dan timeout dua detik. [Wiring Rev.5](../../docs/id/MANUAL.md#rev-5-wiring) · [Opsi arah dan timing](../../docs/id/MANUAL.md#sketch-wiring-and-timing)

## Jalankan uji

Atur **Arduino IDE Serial Monitor INPUT ke 115200 baud dan Newline**, ketik `status`, lalu tekan **Enter/Send**. Untuk menjalankan resep di bawah, masukkan satu baris nonkomentar ke input yang sama dan tekan **Enter/Send**, lalu tunggu hasil sebelum melanjutkan. Jika perlu bantuan, salin **OUTPUT** dari Serial Monitor ke chat dukungan beserta pengaturan serial dan kondisi sambungan yang diamati.

| Tujuan atau observasi | Resep |
| --- | --- |
| Aktivitas RX tanpa request | [01 RX pasif](cases/01-passive-rx.txt) |
| Echo persis atau tidak ada respons sah | [02 echo/respons](cases/02-echo-or-no-reply.txt) |
| Rentang ID/format terbatas | [03 matriks serial](cases/03-serial-matrix.txt) |
| Bedakan exception sah dari data terbaca | [04 exception register](cases/04-register-exception.txt) |
| Audit panjang register tanpa menganggapnya energi | [05 map mentah](cases/05-raw-map-audit.txt) |
| Decode counter sekunder dengan CT/PT eksplisit | [06 kWh terkonfigurasi](cases/06-configured-kwh.txt) |
| Bandingkan budget timeout | [07 perbandingan timeout](cases/07-timeout-comparison.txt) |
| Bandingkan urutan word integer | [08 urutan word](cases/08-word-order-comparison.txt) |

Lihat [perintah runtime](../../docs/id/MANUAL.md#sketch-runtime-reference) untuk contoh tambahan, [arti hasil](../../docs/id/MANUAL.md#sketch-read-the-result) untuk menafsirkan balasan, serta [profil meter](../../docs/id/REFERENCE.md#meter-profiles) untuk peta register. Uji host menjalankan kedelapan resep pada sketch ini. Gunakan [catatan penerimaan](../../docs/id/MANUAL.md#acceptance-record) untuk mencatat hasil perangkat secara terpisah.
