# Flow meter gas UNILAND

[Bahasa Inggris](../FLOW_METER.md) · **Bahasa Indonesia**

## Pilih dan baca meter

Buka **Koneksi meter → Mode meter**, pilih **Flow meter gas**, atur batas skala dalam Nm³/h, lalu simpan. Dashboard menunjukkan mode aktif setelah penyimpanan terverifikasi. Mode dan skala dipulihkan saat restart. Unit yang belum memiliki record mode memulai dalam mode Meter listrik.

Gunakan rangkaian RS485 Energy Station yang sama dan terminal komunikasi meter yang ditetapkan untuk instalasi. Ikuti [wiring board Rev.3](WIRING.md) untuk GPIO47 TX, GPIO48 RX, dan GPIO4 ke DE serta /RE yang disatukan. Profil flow memakai slave 1, 9600 baud, 8N1, dan arah manual. Verifikasi profil dan pembacaan di titik uji yang disetujui sesuai [panduan upstream](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/docs/OPERATING_GUIDE.md).

Ikhtisar menampilkan speedometer debit standar, total volume standar, debit aktual, tekanan, dan suhu. Skala awal 50 Nm³/h. Jika debit melewati skala, jarum berhenti di ujung dan angka tetap menunjukkan pembacaan. Angka dan jarum hilang ketika sampel gagal atau kedaluwarsa. Nol adalah pembacaan yang sah. Pengaturan reduced motion mematikan animasi. Halaman utama OLED menunjukkan debit standar. Panel UART dapat memeriksa byte yang tertangkap sambil pembacaan berlanjut.

## Profil Modbus

Reader memakai transport FC03 bersama untuk membaca 12 word sekaligus mulai PDU 0. Request slave 1 adalah `01 03 00 00 00 0C 45 CF`. Panjang, fungsi, slave, dan CRC diperiksa sebelum nilai Float32 CDAB didekode. Peta dan frame lapangan berasal dari [kontrak data UNILAND](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/docs/DATA_CONTRACT.md) serta [fixture tangkapan respons](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/tests/field_frames.hpp).

| PDU berbasis nol | Field | Satuan |
| --- | --- | --- |
| 0 | Suhu | °C |
| 2 | Tekanan | kPa |
| 4 | Debit aktual | m³/h |
| 6 | Debit standar | Nm³/h |
| 8 dan 10 | Komponen high dan low total | Direkonstruksi menjadi Nm³ |

Kondisi standar ialah 20 °C dan 101,325 kPa. Total dihitung sebagai `double(high) × 100 + double(low)`. Decoder menolak nilai non-finite, high pecahan atau di luar batas, serta low di luar [0, 100). Sampel diperbarui hanya setelah semua field valid. Jeda polling normal satu detik setelah transaksi, timeout 450 ms, dan jeda naik menjadi lima detik setelah tiga kegagalan. Sampel kedaluwarsa setelah 3,5 detik.

## Batas data

Hanya satu mode produksi yang memakai UART1. Pergantian menunggu transaksi aktif selesai, memverifikasi penyimpanan mode baru, lalu membersihkan sampel live sebelum membaca peta yang baru. Interval listrik terputus saat pergantian. Checkpoint yang sudah selesai tetap bisa dibuka. Saat kembali ke Meter listrik, profil dan koneksi yang tersimpan dipakai lagi. Jika kedua record mode gagal diverifikasi, perangkat menunggu penyimpanan eksplisit sebelum mulai polling.

Pada rilis ini pembacaan gas tersedia sebagai data live. Arsip listrik tetap tersedia dari **Perangkat & arsip**. Payload Energy Station v1 untuk LoRa dan HTTPS memuat data dan arsip listrik. Pembacaan gas tidak dikirim melalui jalur tersebut. Scan dan konsol maintenance khusus listrik memerlukan mode Meter listrik. Pengamatan byte UART tersedia di kedua mode.

`/api/status` memberi `meterSource` dengan `mode`, `ready`, `degraded`, dan `gaugeMax`. Dalam mode flow aktif, `gas.sample` bernilai null sampai ada data valid yang masih segar. Field sampel ialah `standard`, `actual`, `total`, `temperature`, `pressure`, dan `ageMs` dalam satuan di atas. POST terautentikasi `/api/meter-source` menerima `mode=power|flow` dan `gaugeMax` bilangan bulat 1–10.000.000. HTTP 202 berarti permintaan masuk antrean. Hasil eksekusi memastikan penyimpanan terverifikasi.
