# Diagnosis crash

[English](../CRASH_DIAGNOSIS.md) · **Bahasa Indonesia** · [Listrik terputus](POWER_LOSS.md) · [Dashboard web](WEB.md)

Panduan ini menjelaskan cara mengetahui penyebab stasiun melakukan restart tanpa kabel serial terpasang. Mulai 4.2.0-rc.4 firmware menyimpan tiga bukti yang bertahan setelah restart: alasan reset ESP-IDF pada boot saat ini, riwayat boot singkat di NVS, dan core dump ESP-IDF yang ditulis SDK ke partisi flash `coredump` (`0x7F0000`, 64 KiB) ketika CPU mengalami panic.

## Arti setiap alasan reset

Dashboard menampilkan alasan ini di **Device → Restart dan pemulihan checkpoint**, dan `GET /api/crash` mengembalikannya sebagai `resetReason`.

| Alasan | Penyebab umum | Yang perlu diperiksa |
| --- | --- | --- |
| `power_on` | Catu daya dinyalakan atau terputus | Normal setelah listrik padam. Entri berulang tanpa ada yang mematikan daya menandakan konektor longgar. |
| `software_restart` | Restart dari dashboard, perubahan pengaturan yang memerlukan restart, atau jalur pemulihan | Normal jika operator memintanya. |
| `panic` | Fault firmware: alokasi gagal, pointer tidak valid, assertion | Core dump biasanya tersimpan. Unduh lalu dekode backtrace-nya. |
| `task_watchdog`, `interrupt_watchdog`, `other_watchdog` | Task yang diawasi melewati tenggat atau interupsi berhenti berjalan | Periksa keluaran panic pada serial dan gunakan core dump untuk memeriksa stack task. |
| `brownout` | Tegangan catu turun, biasanya saat burst pengiriman Wi-Fi atau LoRa | Ukur catu 5 V saat berbeban dan perpendek atau pertebal kabel USB. Core dump tidak ditulis. |
| `external_pin` | Tombol RST atau adaptor serial USB me-reset board | Normal saat flashing atau saat serial monitor dibuka. |

Riwayat boot menyimpan delapan alasan terakhir, yang terbaru di depan, beserta penghitung total boot. Riwayat disimpan di NVS dengan kunci `boot_hist` dan CRC tersendiri. Catatan yang rusak membuat riwayat dimulai ulang dan tidak menghambat startup.

## Bukti kondisi heap dari sesi sebelumnya

Setiap detik, task dashboard menyimpan sampel ber-CRC di memori RTC yang dapat bertahan setelah restart. Sampel mencakup waktu aktif dalam detik, heap bebas, nilai minimum heap bebas sejak boot, blok bebas terbesar dalam byte, jumlah klien yang terhubung ke AP stasiun, dan ID jalur API terakhir yang diproses. Jika data yang tersimpan masih valid setelah restart, tab Device menampilkan sampel terakhir dan stasiun mencetak satu baris `[Boot] Previous run`. Sampel lengkap tersedia sebagai `previousRun` di `/api/crash` dan sebagai `recovery.previousRun` di `/api/status`. Field `lastApiId` disertai `lastApiPath` dengan nama jalur tetap tanpa parameter kueri. Reset saat daya dinyalakan mengabaikan sampel RTC. Field ini juga dapat kosong jika restart terjadi saat startup atau ketika penulisan sampel terputus.

Stasiun juga mencetak `[Heap] free=... min=... largest=... ap_clients=... uptime=...` setiap 60 detik. Buka **Arduino IDE Serial Monitor** pada **115200 baud** dan salin baris OUTPUT yang muncul ke obrolan dukungan teknis bersama baris reset dan watchdog. Sampel terakhir menggambarkan kondisi heap sebelum restart. Ukuran blok terbesar penting karena alokasi dapat gagal meskipun total heap bebas lebih besar daripada ukuran blok yang diminta.

## Membaca ringkasan crash

`crash.elfMatch` membandingkan prefiks ELF tersimpan dengan build aktif dan melaporkan `match`, `different`, atau `unknown`. Prefiks yang berbeda menunjukkan dump dari build lain. Prefiks yang cocok mengidentifikasi build dan dump itu masih bisa berasal dari boot sebelumnya. Alasan reset terakhir dilaporkan terpisah.

Jika core dump yang valid tersedia, dashboard menampilkan panel **Catatan crash tersimpan** berisi nama task, program counter tempat fault terjadi, alasan panic, dan backtrace sebagai satu baris alamat heksadesimal. Field yang sama tersedia sebagai `recovery.crash` di `/api/status` dan sebagai `crash` di `/api/crash`.

Untuk mendekode backtrace Anda memerlukan `firmware.elf` dari build yang persis mengalami crash. Panel menampilkan 16 digit heksadesimal pertama SHA-256 ELF tersebut sehingga dapat dicocokkan dengan `firmware/.pio/build/heltec_v3/firmware.elf` atau paket rilis. Pada terminal komputer di dalam repositori, jalankan:

```text
~/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-addr2line -pfiaC -e firmware/.pio/build/heltec_v3/firmware.elf <alamat backtrace dari panel>
```

Hasilnya menampilkan fungsi dan baris sumber untuk setiap alamat. Baris pertama biasanya jalur abort SDK, dan baris pertama dari `firmware/src` atau `firmware/lib` adalah tempat fault firmware dimulai.

Setelah reset karena task watchdog, dump biasanya mencatat task `IDLE` sebagai task yang sedang berjalan. Di keluaran panic pada serial, cari task yang tercantum di bawah **did not reset the watchdog** untuk mengetahui task yang melewati tenggatnya. Periksa stack task itu pada dump lengkap untuk mencari lokasi task tertahan.

## Mengunduh dan menghapus core dump

Core dump mentah berisi stack task dan isi RAM lain, yang dapat memuat potongan kredensial yang sedang dipakai saat crash. Karena itu stasiun hanya mengirimkannya ke klien yang terhubung ke access point milik stasiun, dan hanya dengan token sesi dashboard yang aktif.

1. Hubungkan ponsel atau laptop ke access point stasiun dan buka dashboard pada alamat AP.
2. Di **Device → Catatan crash tersimpan**, pilih **Unduh core dump**. Nama berkasnya `coredump-<awalan elf>.bin`.
3. Simpan berkas secara privat. Bagikan hanya kepada orang yang memelihara firmware.
4. Pilih **Hapus catatan crash** lalu konfirmasi. Dump tersimpan dan ringkasannya akan hilang. Sampel sesi sebelumnya tetap terlihat jika masih valid.

Route unduh dan hapus menjawab `403 ap_required` jika permintaan datang melalui antarmuka Wi-Fi klien stasiun. Dalam mode dual, gunakan alamat AP meskipun perangkat sudah terhubung ke jaringan AP. Ringkasan tetap dapat dibaca dari kedua antarmuka. Jika unduhan melaporkan memori hampir habis, tunggu beberapa detik lalu coba lagi. Jika sesi dilaporkan kedaluwarsa setelah restart, muat ulang dashboard.

Untuk mendekode seluruh dump pada terminal komputer, pasang alat core dump ESP-IDF (`pip install esp-coredump`) lalu jalankan:

```text
esp-coredump info_corefile --core-format raw --core coredump-<awalan elf>.bin firmware/.pio/build/heltec_v3/firmware.elf
```

Laporannya menampilkan setiap task, stack-nya, dan register pada saat fault.

## Keterbatasan yang diketahui

Brownout atau listrik yang padam mendadak dapat menghentikan CPU sebelum SDK sempat menulis core dump. Partisi core dump menampung satu catatan, dan crash berikutnya menggantikannya. Unduh catatan segera setelah restart yang tidak terduga, lalu hapus agar panel hanya melaporkan fault baru. Panic handler SDK menulis dump. Aplikasi menyimpan sampel heap satu detik secara terpisah, sehingga sampel bisa berasal dari sebelum permintaan yang memicu crash. Jika heap terlalu kecil untuk mengurai permintaan atau koneksi terputus di tengah transfer, dashboard melaporkan unduhan yang tidak selesai.
