# Sesi S18 -- penulisan ulang log engine

## Akar masalah ("log tidak terupdate")
`TVPLoggingToFile` bernilai false secara bawaan; log ke berkas baru dimulai oleh `TVPOnError` (saat ada error) atau opsi `-forcelog`.
Game yang berjalan tanpa error tidak menulis apa pun ke `krkr.console.log` -- seluruh log hanya ada di memori. Berkas yang tampak "membeku"
adalah sisa sesi terakhir yang mengalami error.

## Perubahan (`DebugIntf.cpp`, `LogFileUtil.h`)
- Log berkas AKTIF sejak awal (di `TVPSetLogLocation`). Matikan dengan `-forcelog=no`. 500 baris terakhir yang sudah ada ikut ditulis.
- Kegagalan membuka/menulis tidak lagi permanen: dicoba ulang tiap 5 detik. Pointer `FILE*` tidak lagi menggantung setelah gagal (Log, Clear).
- Lokasi berurutan: `<savedata>/krkr.console.log`, `/storage/emulated/0/krkr2_console.log` (Android, bisa dibaca dari Termux), direktori tulis aplikasi.
- Rotasi: bila berkas > 8 MB saat dibuka, dipindah ke `krkr.console.log.old` (menimpa .old lama).
- Awal tiap sesi: `Logging to <lokasi> started on YYYY-MM-DD HH:MM:SS` (dulu waktunya kosong di Android) dan
  `[k2build] <tag> | dikompilasi <tanggal jam>` -- cara cepat memastikan APK baru yang berjalan.
- Cermin ke logcat dengan tag `krkr2` (jalur kedua).

## Uji
`bash tests/tjs_host/logfile_test.sh` (fallback, rotasi, append/clear, waktu, pemotongan logcat; ASan/UBSan).
Glue di DebugIntf.cpp lolos `-fsyntax-only`; BELUM diuji di perangkat.
