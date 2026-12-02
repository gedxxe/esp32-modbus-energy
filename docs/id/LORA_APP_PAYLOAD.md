# Payload aplikasi LoRa v1

[Bahasa Inggris](../LORA_APP_PAYLOAD.md) · **Bahasa Indonesia**

Spesifikasi ini menetapkan byte aplikasi yang dapat dikirim perangkat pencatat meter ke integrasi Adaptive-LoRa mendatang. Firmware yang didistribusikan hanya menggunakan [protokol wire Energy Station v1](LORA_PROTOCOL.md). Payload aplikasi v1 memiliki kolom versi tersendiri dan saat ini diuji di komputer.

## Batas ukuran payload

Adaptive-LoRa pada commit `e6181be081638f9ebb29b0a94bff488161cdcfbf` menetapkan batas frame 96 byte dan header 28 byte, sehingga tersisa 68 byte untuk payload. Prefiks multiclient berukuran empat byte, sehingga `PayloadPort` menyediakan 64 byte. Runtime secure adaptive membatasi setiap klien hingga 32 byte. Runtime meneruskan batas dari roster ke link, menolak pengiriman yang lebih besar, dan menolak payload yang melebihi batas yang diumumkan untuk klien. Lihat `include/project_config.h:22,33–34`, `src/common/protocol/multiclient_protocol.h:34–35`, `src/app/payload_port.h:29–34,50`, `include/research_roster.h:6–9`, `src/app/firmware_runtime.cpp:196–197,286–288`, dan `src/app/multiclient_link.cpp:72,742–744` pada commit tersebut.

Konstanta firmware `PAYLOAD_CEILING` merupakan kontrak antar-repositori dan harus sesuai dengan `multiclient::kBenchPayloadBytes` pada build gateway. Perbarui konstanta dan spesifikasi ini bersamaan jika nilai pada gateway berubah. Frame DATA secure wire v7 yang dikirim melalui radio berukuran 48 byte ditambah panjang payload aplikasi, termasuk tag autentikasi 16 byte. Lihat `src/common/protocol/multiclient_protocol.h:112` dan `src/common/protocol/secure_wire.h:9`.

ACK Adaptive-LoRa mengonfirmasi bahwa callback penerima di gateway telah menerima byte tersebut. Penyimpanan di website memerlukan hasil pengiriman tersendiri. Versi ini tidak memuat pembacaan gas langsung atau heartbeat. Pembacaan gas langsung dianggap kedaluwarsa setelah sekitar 11 detik, sedangkan interval penjadwalan LoRa 15 detik atau lebih. Desain gateway berikutnya dapat menetapkan cara pelaporan status kehadiran.

## Susunan biner

Semua kolom multibyte menggunakan little-endian. `f32` dan `f64` menyimpan nilai IEEE 754 binary32 dan binary64. Setiap jenis dimulai dengan tiga byte yang sama.

| Offset | Tipe | Kolom | Nilai |
| ---: | --- | --- | --- |
| 0 | u8 | Magic | `0x4D` |
| 1 | u8 | Versi | `1` |
| 2 | u8 | Jenis | `1` checkpoint listrik, `2` telemetri listrik, `3` rekaman gas per jam |

| Jenis | Kolom setelah jenis (offset byte) | Total byte |
| --- | --- | ---: |
| Checkpoint listrik | `u8 profil` (3), `u8 slot` (4), `u16 hari WIB` (5), `u8 offset awal` (7), `u8 offset tangkap` (8), `f64 energy_kwh` (9) | 17 |
| Telemetri listrik | `u8 profil` (3), `u8 flags` (4), `u32 ID boot` (5), `u32 nomor urut` (9), `u32 captured_utc` (13), `f64 energy_kwh` (17), `f32 current_a` opsional (25) | 25 atau 29 |
| Rekaman gas per jam | `u8 jam UTC` (3), `u16 hari UTC` (4), `u8 offset awal` (6), `u8 offset tangkap` (7), `f64 total_nm3` (8), `f32 temperature_c` (16), `f32 pressure_kpa` (20), `f32 actual_m3h` (24), `f32 standard_nm3h` (28) | 32 |

Profil listrik memakai [ID profil listrik](METER_PROFILES.md) yang valid dan tetap, termasuk ID profil historis. Slot checkpoint listrik adalah `0..9`, dan harinya memakai `CaptureDay.number` dalam WIB. Profil gas tersirat sebagai `gas-turbine`. Indeksnya adalah jam UTC `0..23`, dan harinya diperoleh dari epoch jadwal jam UTC dibagi 86.400. Codec memeriksa kedua nomor hari terhadap rentang kalender yang sudah berlaku, dengan nomor hari terakhir 47.481. Encoder memeriksa nomor hari sebelum mengubahnya menjadi `u16`.

Waktu checkpoint dipulihkan dengan menambahkan offset detik ke `captureTarget(day, slot)` untuk listrik atau `hourAt(day, hour)` untuk gas. Kedua offset harus berada dalam rentang 0–5 detik. Waktu tangkap harus sama dengan atau sesudah waktu awal, dengan selisih paling banyak dua detik. Telemetri membawa detik epoch UTC absolut. ID boot dan nomor urut harus bukan nol. Bit 0 bernilai satu jika arus tersedia, dan bit flag lainnya harus nol. Format ini tidak memiliki byte cadangan.

Codec memeriksa panjang yang tepat sesuai jenis dan flag. Energi, arus jika ada, dan volume total gas harus berhingga. Arus juga harus dapat disimpan sebagai binary32. Formatter gas mengabaikan pengukuran opsional yang tidak berhingga. Pembentuk event website menerapkan aturan penerimaan dan pemformatan yang sudah berlaku.

## Identitas gateway dan pengiriman ke website

Gateway menyimpan pemetaan eksplisit untuk setiap ID klien LoRa yang terautentikasi.

| Kolom pemetaan gateway | Sumber |
| --- | --- |
| ID klien LoRa | Identitas pengirim Adaptive-LoRa yang dikonfigurasi |
| `device_id` | Pendaftaran perangkat pencatat di website |
| `meter_id` | Pendaftaran meter yang dipasangkan di website |
| `meter_profile` | Kunci profil website. Nilainya harus sesuai dengan ID profil listrik atau profil gas yang tersirat. |

Konfigurasikan pemetaan ini di gateway. Gateway tidak boleh menurunkan pengenal website dari payload, ID klien LoRa, MAC pabrik, atau slave ID Modbus.

Website memvalidasi request, membentuk ulang event dengan urutan kunci tetap, lalu menghitung hash dari `JSON.stringify` atas objek hasil normalisasi. Spasi dan urutan kunci dalam request tidak memengaruhi hash. Nilai tetap harus sama, termasuk ID, timestamp, string desimal dengan enam angka pecahan, serta ada atau tidaknya pengukuran opsional. Untuk `device_id` dan `event_id` yang sama, website mengembalikan 200 dengan tanda duplikat jika hash cocok dan 409 `EVENT_CONFLICT` jika hash berbeda. Lihat commit website `77a0cca70b00db886c3b8d6baf71707ee204e7b0`, `iot-contract.js:165–247,249–338`, dan `server/iot.js:88–97,162–172`.

Untuk checkpoint listrik dan gas, kolom yang dikirim mempertahankan nilai yang diperlukan untuk menghasilkan JSON HTTPS perangkat yang identik hingga ke tingkat byte. Kedua jalur menghasilkan nilai normalisasi yang sama untuk pembacaan dan pemetaan yang sama. Untuk telemetri, pembandingan memakai pembentuk event yang sama setelah arus dibulatkan ke binary32, lalu dikonversi ke double sebelum diformat. String desimal hasilnya dapat berbeda dari nilai double asli pada perangkat. Perangkat tidak boleh memakai pasangan ID boot dan nomor urut yang sama pada kedua jalur karena hal itu akan memakai ulang `live_<boot>_<seq>` dan dapat memicu 409. Integrasi perangkat berikutnya akan menetapkan identitas telemetri melalui satu pemilik. Gateway meneruskan identitas yang diterima.

[Vektor kanonis](../lora-app-payload-v1-vectors.json) memuat heksadesimal, jumlah byte, dan JSON website yang persis untuk kedua jenis checkpoint dan kedua varian telemetri.
