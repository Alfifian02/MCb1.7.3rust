# Biner APK 1.3.9 vs source build 1.3.9 vs fork — apa yang hanya ada di biner (S19)

Pertanyaan: kenapa APK 1.3.9 menampilkan gambar game dengan benar, sedangkan fork (yang dibangun dari source 1.3.9) tidak?
Jawaban terbukti: **APK memuat implementasi plugin yang tidak ada di source build.** Source 1.3.9 hanya menyertakan inti
engine + beberapa plugin; `motionplayer`/`emoteplayer`/`PSBFile` dan sekumpulan ekstensi `Window` adalah kode biner-saja.

## Metode (dapat diulang)
`python3 script/apk_only_idents.py libgame.so <source build> src/ docs/spec/apk_only_identifiers.tsv`
- Semua string UTF-16LE (≥4 karakter, bentuk identifier) di `libgame.so` arm64 APK → **2.427** identifier.
- Dibuang yang muncul sebagai token di source build 1.3.9 → **1.387** hanya ada di biner (daftar: [`apk_only_identifiers.tsv`](apk_only_identifiers.tsv), kolom 3 = fork sudah punya; 279 setelah S19, 201 sebelumnya).
- Banyak dari 1.387 itu sekadar nama method/properti TJS milik game atau plugin lain; yang bermakna adalah **klaster alamat berdekatan** = satu modul.
- ⚠️ Ini perbandingan **string**, bukan simbol: `libgame.so` di-strip (hanya 1 simbol yang mengandung "motion"). Cara baca fungsi per fungsi tidak ada; perilaku disimpulkan dari bytecode skrip game + data.

## Bukti utama (alamat file di `libgame.so`)
| String (UTF-16) | Alamat | Source build 1.3.9 | Fork (sebelum S19) |
|---|---|---|---|
| `motionplayer.dll` (nama modul) | 0x14d4222 | tidak ada | stub |
| `emoteplayer.dll` (nama modul) | 0x14bf2b8 | tidak ada | tidak ada |
| `Motion::ResourceManager` (pesan galat) | 0x14d58ae | tidak ada | — |
| `MotionPlayer.findSource` (pesan galat tekstur) | 0x14d5290 | tidak ada | — |
| `D3DEmotePlayer` (8 kemunculan, "TODO: implement ...") | 0x14be8d6 | tidak ada | — |
| `PSBFile`, `PSBValueClass` | 0x14c57cc, 0x14c57b0 | tidak ada | tidak ada |
| `LayerTypeMotion`, `__Private_Motion_GLLayer` | 0x14d675a, 0x14d6af8 | tidak ada | hanya konstanta placeholder |

Klaster Motion = 0x14d512a–0x14d718c (183 identifier: `loadSource`, `findSource`, `SourceCache`, `bezierPatch`, `stencilType`,
`meshDivision`, `unloadAll`, `isExistMotion`, `findMotion`, `requireLayerId`, ...). Klaster PSB = 0x14c57b0–0x14c80e8 (147).
Kesimpulan: modul `motionplayer` dan `emoteplayer` adalah plugin terpisah yang **dikompilasi masuk** ke `libgame.so` APK, tanpa sumber publik
(`Kirikiroid2 dll list.csv`: tidak ada sumber untuk `motionplayer.dll`, `emoteplayer.dll`, `PSBFile.dll`).

## Kelas kedua: ekstensi `Window` (windowEx)
Biner APK memuat nama-nama berikut, **semuanya tidak ada di fork maupun source build**: `getNotificationNum`, `setMessageHook`,
`registerExEvent`, `getClientRect`, `getWindowRect`, `getNormalRect`, `getCursorPos`, `getDisplayMonitors`, `getMonitorInfo`,
`ncHitTest`, `nchtCaption/SysMenu/Menu/MinButton/MaxButton`, `exSystemMenu`, `focusMenuByKey`, `maximized`, `showRestore`,
`disableResize`, `setWindowIcon`, `resetWindowIcon`, `MenuItem.rightJustify`. Skrip game memakai 72 nama windowEx
(`mainwindow.tjs`, `override.tjs`, `keybinder.tjs`); log fork 2026-12-02 jatuh pada `Window.getNotificationNum` (keybinder.tjs ip 220).
Sumber upstream `windowEx` (di `src.zip`) memakai HWND/menu/IME Win32, jadi tidak bisa dipakai di Android; biner APK punya pengganti
sendiri. Tiruan aman di fork: [`windowEx_shim.md`](windowEx_shim.md).

## Yang BUKAN pembeda (sudah diperiksa)
- `msdfrender` / `PreRenderFontEx` ("msdfrender not linked: headfont_atlas.png" di log): **tidak ada di APK juga** (0 string). Itu jalur fallback game sendiri; abaikan.
- `.pbd` (sprite berdiri, logo): dimuat native oleh engine (`LoadPBD.cpp`), `[k2test] pbd: 1920x1080 ...` di log membuktikan jalurnya hidup.
- `.pimg` (CG) dan `.psb` (thumbnail): berisi resource `.tlg` + `layers`; string `pimg` **tidak ada** di APK, sedangkan `PSBFile` ada. ASUMSI: skrip game memuatnya lewat `PSBFile`; belum dibuktikan (log belum menunjukkan pemakaian). Lihat "Belum" di `motionplayer_protokol_S19.md`.

## Akibat praktis
Setiap game dengan Motion/emote/windowEx akan gagal serupa di fork sampai plugin pengganti ada **di engine**. Menambal per game lewat
`.xp3` (mis. `yuzu_default.tjs`) tidak skala; perbaikan S19 ditaruh di engine (`motionplayer_stub.cpp`, `motion/MotionRender.h`, `windowEx_shim.cpp`).
