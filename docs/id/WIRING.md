# Wiring Heltec V3.4

[Bahasa Inggris](../WIRING.md) · **Bahasa Indonesia**

![Diagram logis Heltec Rev.3](../assets/wiring-overview.svg)

Gunakan USB atau catu DC 5 V terisolasi untuk perfboard. Jauhkan 220 VAC dari perfboard dan biarkan area HLK yang belum dirutekan tanpa tegangan. Gunakan Heltec sebagai satu-satunya master pada bus RS485.

Baca tabel dari sisi komponen, dengan USB di kanan. Diagram menunjukkan koneksi logis. Label 3V3 dan GND yang berulang menandai jalur bersama. Periksa label modul sebelum menyolder.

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

Gunakan transceiver RS485 yang sudah dikonfirmasi kompatibel dengan 3,3 V dan modul buzzer pasif tiga pin dengan rangkaian inputnya sendiri. GPIO5 memainkan melodi singkat saat mulai dan alarm dua nada yang berselang. Buzzer aktif dapat berbunyi putus-putus dengan frekuensinya sendiri. Firmware tidak dapat mendeteksi jenis modul. Modul yang terpasang dipicu level LOW: modul berbunyi selama inputnya LOW. Mulai 4.2.0-rc.2 firmware membuat GPIO5 HIGH sebagai langkah pertama `setup()` dan memakai output PWM terbalik, sehingga diam berarti HIGH tetap dan nada berupa gelombang kotak. Di antara reset dan langkah pertama itu pin mengambang sesaat. Jika modul berbunyi singkat saat reset atau flashing, pasang pull-up 10 kΩ dari input modul ke 3V3. DS3231 bekerja pada alamat 0x68 dan menyimpan UTC. SQW dan 32K tidak perlu disambungkan. Gunakan catu DC terisolasi atau USB. Area HLK yang belum dirutekan harus tetap tanpa tegangan.

Pada Fort, sambungkan A ke terminal **58/A** dan B ke **59/B**. Jangan sambungkan **70/COM** ke jalur RS485 karena terminal itu merupakan common input sakelar. Gunakan [referensi terminal](METER_PROFILES.md) untuk meter lain.

Status `rtc_not_responding` berarti DS3231 tidak mengirim ACK untuk alamat 0x68. Periksa tegangan 3,3 V pada VCC, GND bersama, SDA di GPIO6, SCL di GPIO7, dan resistor pull-up modul. `i2c_bus_unavailable` menunjukkan bahwa stasiun tidak dapat menginisialisasi bus RTC. `i2c_read_failed` menunjukkan bahwa modul mengirim ACK, tetapi pembacaan register gagal. Setelah gagal, stasiun menunggu 5, 10, 20, 40, 80, 160, lalu 300 detik sebelum mencoba lagi. Pembacaan yang berhasil mengembalikan interval normal. Stasiun dapat mencatat dengan sinkronisasi waktu jaringan terbaru saat RTC tidak tersedia. Pencatatan terjadwal dijeda jika kedua sumber waktu tidak dapat digunakan.

Untuk flow meter turbin gas, gunakan rangkaian Rev.3 yang sama. Hubungkan A ke A dan B ke B. Pin serial prototipe flow terpisah bertabrakan dengan pin RTC dan buzzer Rev.3. [Panduan flow meter](FLOW_METER.md)

Driver manual memberi waktu 100 µs sebelum TX, menunggu UART selesai sebelum melepas jalur, lalu memberi waktu 100 µs setelah kembali ke RX. Untuk [modul otomatis](../assets/rs485-auto.svg), pilih Automatic dan biarkan GPIO4 terbuka.

OLED memakai GPIO17 SDA, GPIO18 SCL, GPIO21 reset, dan GPIO36 untuk Vext. Tombol USER bawaan memakai GPIO0. Tekan setelah reset untuk UI atau pemulihan karena level saat reset menentukan mode boot. LED status Wi-Fi bawaan memakai GPIO35. Lihat [skematik pabrikan](https://resource.heltec.cn/download/WiFi_LoRa_32_V3/schematic/WiFi_LoRa_32_V3.2_Schematic_Diagram.pdf) dan [sambungan LoRa bawaan](LORA.md).
