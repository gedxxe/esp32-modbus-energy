# Wiring Heltec V3.4

[Bahasa Inggris](../WIRING.md) · **Bahasa Indonesia**

![Diagram logis Heltec Rev.5](../assets/wiring-overview.svg)

Gunakan USB atau catu DC 5 V terisolasi untuk perfboard. Jauhkan 220 VAC dari perfboard dan biarkan area HLK yang belum dirutekan tanpa tegangan. Gunakan Heltec sebagai satu-satunya master pada bus RS485.

Baca tabel dari sisi komponen dengan USB di kanan. Penomoran JP3 mengacu pada skematik referensi Heltec V3.2. Koordinat pad mengikuti gambar perfboard Rev.5 milik pemilik, dengan baris A sampai AA dan kolom 1 sampai 22. Cocokkan dengan board V3.4 sebelum menyolder. Saat mengubah wiring Rev.3, lepaskan kabel lama dari GPIO47 dan GPIO48. Diagram menunjukkan koneksi logis. Label 3V3 dan GND yang berulang menandai jalur bersama. Periksa label modul sebelum menyolder.

| Sinyal Heltec | Sinyal modul | Pad Rev.5 |
| --- | --- | --- |
| GPIO42 UART1 TX (JP3.7) | RS485 DI | J16 → K1 |
| GPIO40 UART1 RX (JP3.9) | RS485 RO | J14 ← K4 |
| GPIO41 arah (JP3.8) | RS485 DE dan /RE disatukan | J15 → K2/K3 |
| GPIO6 I²C SDA (JP3.17) | DS3231 SDA | J6 ↔ P13 |
| GPIO7 I²C SCL (JP3.18) | DS3231 SCL | J5 → Q13 |
| GPIO5 PWM (JP3.16) | I/O modul buzzer pasif | J7 → W13 |
| 3V3 | VCC RS485, DS3231 dan buzzer | J21 → AA4, O13, X13 |
| GND | GND RS485, DS3231 dan buzzer | J22 → AA1, N13, V13 |
| Catu DC 5 V terisolasi opsional | 5V dan GND Heltec | A21 dan A22 |

Pasang resistor pull-down 10 kΩ dari GPIO41 (DE dan /RE) ke GND. Resistor ini menjaga transceiver tetap dalam mode terima saat ESP32-S3 reset, sebelum firmware menarik pin ke LOW. GPIO40 sampai GPIO42 adalah pin JTAG pad ESP32-S3. Pin tersebut berfungsi sebagai GPIO selama JTAG memakai USB bawaan, yang merupakan pengaturan default. GPIO47 dan GPIO48 gagal uji loopback level dan UART pada board stasiun sehingga tidak boleh dipakai.

Gunakan transceiver RS485 yang sudah dikonfirmasi kompatibel dengan 3,3 V dan modul buzzer pasif tiga pin dengan rangkaian inputnya sendiri. GPIO5 memainkan melodi singkat saat mulai dan alarm dua nada yang berselang. Buzzer aktif dapat berbunyi putus-putus dengan frekuensinya sendiri. Firmware tidak dapat mendeteksi jenis modul. Modul yang terpasang dipicu level LOW: modul berbunyi selama inputnya LOW. Pada Rev.5 firmware membuat GPIO5 HIGH sebagai langkah pertama `setup()` dan memakai output PWM terbalik, sehingga diam berarti HIGH tetap dan nada berupa gelombang kotak. Di antara reset dan langkah pertama itu pin mengambang sesaat. Jika modul berbunyi singkat saat reset atau flashing, pasang pull-up 10 kΩ dari input modul ke 3V3. DS3231 bekerja pada alamat 0x68 dan menyimpan UTC. SQW dan 32K tidak perlu disambungkan. Gunakan catu DC terisolasi atau USB. Area HLK yang belum dirutekan harus tetap tanpa tegangan.

Pada Fort, sambungkan A ke terminal **58/A** dan B ke **59/B**. Jangan sambungkan **70/COM** ke jalur RS485 karena terminal itu merupakan common input sakelar. Gunakan [referensi terminal](METER_PROFILES.md) untuk meter lain.

Status `rtc_not_responding` berarti DS3231 tidak mengirim ACK untuk alamat 0x68. Periksa tegangan 3,3 V pada VCC, GND bersama, SDA di GPIO6, SCL di GPIO7, dan resistor pull-up modul. `i2c_bus_unavailable` menunjukkan bahwa stasiun tidak dapat menginisialisasi bus RTC. `i2c_read_failed` menunjukkan bahwa modul mengirim ACK, tetapi pembacaan register gagal. Setelah gagal, stasiun menunggu 5, 10, 20, 40, 80, 160, lalu 300 detik sebelum mencoba lagi. Pembacaan yang berhasil mengembalikan interval normal. Stasiun dapat mencatat dengan sinkronisasi waktu jaringan terbaru saat RTC tidak tersedia. Pencatatan terjadwal dijeda jika kedua sumber waktu tidak dapat digunakan.

Untuk flow meter turbin gas, gunakan rangkaian Rev.5 yang sama. Hubungkan A ke A dan B ke B. [Panduan flow meter](FLOW_METER.md)

Driver manual memberi waktu 100 µs sebelum TX, menunggu UART selesai sebelum melepas jalur, lalu memberi waktu 100 µs setelah kembali ke RX. Untuk [modul otomatis](../assets/rs485-auto.svg), pilih Automatic. Sambungkan input TTL modul ke GPIO42 dan output TTL ke GPIO40. Biarkan GPIO41 terbuka.

OLED memakai GPIO17 SDA, GPIO18 SCL, GPIO21 reset, dan GPIO36 untuk Vext. Tombol USER bawaan memakai GPIO0. Tekan setelah reset untuk UI atau pemulihan karena level saat reset menentukan mode boot. LED status Wi-Fi bawaan memakai GPIO35. Lihat [skematik pabrikan](https://resource.heltec.cn/download/WiFi_LoRa_32_V3/schematic/WiFi_LoRa_32_V3.2_Schematic_Diagram.pdf) dan [sambungan LoRa bawaan](LORA.md).
