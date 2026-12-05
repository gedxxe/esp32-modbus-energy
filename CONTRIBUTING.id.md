# Kontribusi

[English](CONTRIBUTING.md) · **Bahasa Indonesia**

Baca [AGENTS.md](AGENTS.md) sebelum mengubah firmware. UART, Preferences dan tracker hanya dimiliki task akuisisi core 1. UI mengirim nilai perintah melalui queue. Jangan menambah write register meter atau menggeser register untuk mengatasi masalah wiring.

## Lingkungan dan pemeriksaan

Jalankan `python tools/setup-core.py` dari terminal komputer di root repositori untuk memasang pioarduino Core 6.1.19. Pengujian logika memerlukan g++ dengan dukungan C++11, sedangkan generator dan alat pemeriksaan memakai Python 3.10 atau lebih baru. Source browser memakai Node **24.22.1** dan `npm ci`. Build PlatformIO biasa tidak memerlukan Node karena header web sudah disertakan dan diverifikasi hash.

```powershell
.\tools\test.ps1
python tools/generate_docs.py
python tools/check_docs.py
npm run check:web
npm run test:ui
cd firmware
pio run -e heltec_v3
```

Pada Linux/macOS: `g++ -std=c++11 -Wall -Wextra -Werror -Ifirmware/include firmware/test/test_energy.cpp firmware/src/oled_frames.cpp -o /tmp/fort-test && /tmp/fort-test`. Untuk Chromium gunakan `npx playwright install chromium`. Alternatif Edge adalah `node tools/preview-test.cjs playwright msedge`.

## Source web dan dokumentasi

Ubah `web/Application.jsx`, view di `web/views/`, `web/i18n.js`, atau `web/styles.css`, kemudian `npm run build:web`. Jangan mengedit header gzip hasil generasi. `npm run check:web` membandingkan hasil build di memori. Guard PlatformIO memeriksa hash tanpa Node. Payload gzip dibatasi hingga 168 KiB.

Bahasa Inggris menjadi bahasa utama. Tambahkan panduan pengoperasian ke [manual](docs/id/MANUAL.md) dan spesifikasi teknis ke [referensi](docs/id/REFERENCE.md). Perbarui edisi Inggris dan Indonesia bersama-sama. Edit SVG melalui `tools/generate_docs.py`, lalu periksa render dan overflow. Screenshot harus dilabeli simulasi. Pin, terminal Fort 58/59, dan perbedaan 70/COM harus konsisten dengan firmware serta manual.

Tes logika diperlukan untuk perubahan parsing, kualitas interval, recovery dan debounce. Tes browser memakai byte gzip firmware dengan API simulasi. Tes tidak membuktikan performa fisik UART/I2C/radio. Catat hasil nyata dan batasnya pada [VALIDATION](docs/id/VALIDATION.md).

Cache build lokal dan dependency terpasang boleh dihapus setelah verifikasi. PlatformIO membuat ulang library/hasil build, sedangkan `npm ci` memasang ulang dependency web. Header/manifest browser dan aset dokumentasi yang tersimpan di Git harus tetap tersedia.

## Versi, paket dan lisensi

Samakan versi di `version.h`, `package.json`, lockfile, lencana, dan changelog. Build `heltec_v3` setelah perubahan terakhir pada firmware atau web, lalu jalankan `python tools/package.py` dari terminal komputer di root repositori. Periksa offset komponen melalui [panduan flashing](docs/id/MANUAL.md#release-images) dan cocokkan SHA-256 pada manifest dengan isi ZIP. Sertakan source web, pemberitahuan lisensi, manual, referensi, dan aset. Keluarkan cache build, dependency terpasang, serta file sementara.

Kode orisinal tetap GPL-3.0-only. React Bits memakai MIT + Commons Clause, bukan plain MIT atau GPL. Simpan lisensi dan provenance upstream-nya. React/React DOM/GSAP serta manual Fort tetap memakai ketentuan masing-masing. Lihat [NOTICE](NOTICE). Publikasi source dan publikasi binary merupakan operasi terpisah.

## Library meter bersama dan gaya penulisan

Perubahan transport serta diagnostik dilakukan pada FortTransport.h dan FortDiagnostics.h dalam firmware/lib/FortMeter, lalu diuji dengan source ModbusMaster sebenarnya. Header/generator lama merupakan jalur kompatibilitas, sedangkan perubahan source upstream harus dicatat pada hash serta patch provenance. INO mandiri dan ZIP Arduino tetap memakai source yang sama dengan produksi.

Tuliskan alur dan alasan desain dalam paragraf yang tersambung, dengan langkah konkret atau tabel ketika pembaca perlu bertindak dan membandingkan. Gunakan kalimat lengkap dan hubungkan rincian yang menjelaskan keputusan teknis yang sama.
