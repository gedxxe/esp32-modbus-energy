# Wiring Heltec V3.4

[Bahasa Inggris](../WIRING.md) · **Bahasa Indonesia**

![Diagram logis Heltec Rev.3](../assets/wiring-overview.svg)

Tabel mengikuti gambar perfboard Rev.3 dari sisi komponen dengan USB di kanan. Periksa label modul fisik sebelum menyolder. Diagram memperlihatkan koneksi logis. Label 3V3 dan GND yang berulang adalah jalur bersama.

| Sinyal Heltec | Sinyal modul | Pad Rev.3 |
| --- | --- | --- |
| GPIO47 UART1 TX | RS485 DI | J1 → A11 |
| GPIO48 UART1 RX | RS485 RO | I1 ← D11 |
| GPIO4 arah | RS485 DE dan /RE disatukan | H10 → B11/C11 |
| GPIO6 I²C SDA | DS3231 SDA | F10 ↔ M16 |
| GPIO7 I²C SCL | DS3231 SCL | E10 → M17 |
| GPIO5 PWM | I/O modul buzzer pasif | G10 → M24 |
| 3V3 | VCC RS485, DS3231 dan buzzer | U10 → D27, M15, M25 |
| GND | GND RS485, DS3231 dan buzzer | V10 → A27, M14, M23 |
| Catu DC 5 V terisolasi opsional | 5V dan GND Heltec | U1 dan V1 |

Gunakan transceiver RS485 yang sudah dikonfirmasi kompatibel dengan 3,3 V dan modul buzzer pasif tiga pin dengan rangkaian inputnya sendiri. GPIO5 memainkan melodi singkat saat mulai dan alarm dua nada yang berselang. Buzzer aktif dapat berbunyi putus-putus dengan frekuensinya sendiri. Firmware tidak dapat mendeteksi jenis modul. DS3231 bekerja pada alamat 0x68 dan menyimpan UTC. SQW dan 32K tidak perlu disambungkan. Gunakan catu DC terisolasi atau USB. Area HLK yang belum dirutekan harus tetap tanpa tegangan.

Pada Fort, sambungkan A ke terminal **58/A** dan B ke **59/B**. Terminal **70/COM** adalah common input sakelar. Meter lain mengikuti [referensi profil dan terminal](METER_PROFILES.md). Logger merupakan satu-satunya master Modbus pada jalur Fort. Driver menunggu 100 µs setelah GPIO4 aktif sebelum TX, menunggu UART selesai, lalu memberi waktu 100 µs setelah kembali ke RX. Untuk [modul otomatis](../assets/rs485-auto.svg), pilih Automatic dan biarkan GPIO4 terbuka.

Mode flow mengikuti jalur RS485 Rev.3 pada tabel. Prototipe flow terpisah memakai GPIO4/5/6 untuk serial. Susunan pin itu berbenturan dengan DS3231 Rev.3 pada GPIO6/7 dan buzzer pada GPIO5. Sambungkan terminal A dan B meter ke A dan B transceiver, GPIO47 ke DI, GPIO48 dari RO, serta GPIO4 ke DE dan /RE yang disatukan. [Panduan flow meter](FLOW_METER.md)

OLED memakai GPIO17 SDA, GPIO18 SCL, GPIO21 reset, dan GPIO36 untuk Vext. Tombol USER bawaan memakai GPIO0. Tekan setelah reset untuk UI atau pemulihan karena level saat reset menentukan mode boot. LED status Wi-Fi bawaan memakai GPIO35. Lihat [skematik pabrikan](https://resource.heltec.cn/download/WiFi_LoRa_32_V3/schematic/WiFi_LoRa_32_V3.2_Schematic_Diagram.pdf) dan [sambungan LoRa bawaan](LORA.md).
