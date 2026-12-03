# Diagnostik `[miss]` — berkas yang dicari tetapi tidak ditemukan (S19b)

**Masalah:** game memakai try/catch dan `Storages.isExistentStorage`, sehingga berkas yang tidak ditemukan menghasilkan layar kosong **tanpa jejak** di log
(kasus judul hitam, log 2026-12-02). Diagnostik ini membuat engine sendiri mencatatnya — berlaku untuk semua game, tanpa menambal skrip.

**Perubahan:** `src/core/base/StorageIntf.cpp`, fungsi `TVPLogStorageMiss`, dipanggil dari
- `TVPIsExistentStorage` bila hasilnya false → baris `[miss] isExistentStorage: <nama>`;
- `_TVPCreateStream` pada pembukaan **baca** yang gagal (sebelum melempar `TVPCannotOpenStorage`) → `[miss] open: <nama>`.

**Perilaku:** satu baris per nama unik; maksimal 400 nama (`TVP_STORAGE_MISS_LIMIT`), lalu satu baris `[miss] batas 400 ...` dan berhenti; aman dari banyak thread (critical section);
dimatikan dengan opsi `-logmiss=no`. Tidak mengubah hasil pencarian. Cek sintaks: lolos C++11/C++14, jumlah peringatan berkas **sama** dengan sebelum (9 vs 9).

**Cara membaca:** `grep "\[miss\]" krkr.console.log`. Banyak miss adalah wajar (berkas opsional: `*.ini` pengguna, varian bahasa); yang dicari adalah nama yang terasa **seharusnya ada**
(mis. `title_*.sinfo`, `*.ui`, skrip UI judul, `.pbd`/`.png` judul) atau yang berbeda hanya pada huruf besar/kecil atau ekstensi dibanding isi arsip.

**Belum:** BELUM dibangun NDK / dijalankan. Miss yang ditelan tanpa melalui dua jalur di atas (mis. `Scripts.exec` yang memeriksa lewat jalur lain) tidak tercatat.
