# Protokol Motion yang dipakai game + implementasi S19

Sumber: bytecode skrip game (`system/motion.tjs`, `affinesourcemotion.tjs`, `mainwindow.tjs`, `keybinder.tjs`, dibongkar `script/tjs2dis.py`)
dan berkas data nyata (`title_bg.mtn` 32 MB, `sd302.mtn`). Implementasi: `src/plugins/motionplayer_stub.cpp` (glue TJS),
`src/plugins/motion/MotionRender.h` (Scene/Playback/rasterizer), `src/plugins/motion/MotionCore.h` (parser PSB + evaluator, S18).
**Belum dijalankan di perangkat**; yang diuji = inti di host (golden) + cek sintaks glue terhadap header fork.

## 1. Akar masalah layar hitam (terbukti)
1. Log 2026-12-02: game mencapai `title.ks:35`; latar judul = `title_bg.mtn` (Motion). Stub S17 tidak merender → hitam. Dialog "ゲームを終了しますか？" di tangkapan layar = PNG biasa.
2. **Bug registrasi:** `RM_METHODS` didaftarkan `TJS_STATICMEMBER`; engine **tidak menyalin** member berflag itu ke instance (`tjsNative.cpp:349`, `tjsInterCodeExec.cpp:3003`) → `rm.load()` pada instance = `Member "load" does not exist` (log 01:34:34, dari uji `k2test`; game memakai pola yang sama di `motion.tjs`). Perbaikan: method instance didaftarkan flag 0; hanya `setEmotePSBDecryptSeed/Func` dan `D3DAdaptor.getD3DAvailable` tetap statis.
3. Penyebab dasar: biner APK memuat plugin Motion; source tidak ([`motion_apk_vs_source.md`](motion_apk_vs_source.md)).

## 2. Protokol (dari bytecode)
**TERVERIFIKASI dari bytecode:**
- `motion.tjs`: bila `CanLoadPlugin('emoteplayer.dll')` → link emoteplayer, selain itu `motionplayer.dll`; lalu `Scripts.execStorage('AffineSourceMotion.tjs')`. `new Motion.ResourceManager(window, cacheSize)`; `rm.load(path)`, `rm.unload(path)`, `rm.clearCache()` pada **instance**.
- Tipe penyimpanan: ekstensi `.PSB` → `emote` (`Motion.EmotePlayer`, memakai `metadata.base.chara/motion`); selain itu (`.mtn`) → `motion` (`Motion.Player`).
- Player `.mtn`: `new Motion.Player(rm)`; `player.chara = <objek>`; `player.play(<label>, Motion.PlayFlagForce)`. **Player tidak diberi path**: `chara` dicari di semua resource yang sudah di-load.
- Waktu: `_playTimeline` mengonversi `ms × 60 / 1000` → **60 fps**; `progress(ms)` dalam milidetik (`_drawAffine` memanggil `progress(_interval)` atau `progress(0)`).
- `_drawAffine` hanya berjalan bila `player.motion != ''`. Alur: `progress` → `setDrawAffineTranslateMatrix(a,c,b,d,tx,ty)` dari `transformAreaX/Y(1,1)` (argumen urutan m11,m21,m12,m22,m14,m24) → `draw(layer)`.
- `layer` = `window.motionWorkLayer` = `new Layer(window, primaryLayer)` seukuran layar (`scWidth × pxHeight`), jenis `ltAlpha` (anak layer baru: `Type = ltAlpha`, `LayerIntf.cpp:352`); game sudah `fillRect(neutralColor)` sebelum menggambar. Game memanggil `player.clear(layer, neutralColor)` **hanya bila ada** → tidak didefinisikan (tidak perlu).
- `updateFlip`: `playing` true→false memicu `onMotionStop`; `canSync` = `loopTime < 0 && playing`; `sync`: `skipToSync()` lalu `progress(1)`; `fix`: `progress(1)`.
- `D3DAdaptor` dibuat `(window, scWidth, pxHeight, scWidth/2, pxHeight/2)` → origin = **pusat layar**.

**ASUMSI (ditandai di kode; periksa baris `[motion]` di log):**
1. Matriks akhir = `M(game) × Translate(W/2, H/2)`, W/H = `screenSize` berkas. Alasan: origin D3D di pusat dan uji golden S18 dengan origin tengah cocok dengan tangkapan layar. Bila matriks tidak di-set: identitas.
2. `motion` (getter) = label yang diputar; setelah motion tanpa loop selesai tetap berisi label (frame akhir ditahan, `playing`=false). Alasan: motion statis seperti `normal` (lastTime 1) harus tetap tampil, dan frame pada `lastTime` adalah penanda akhir **tanpa konten** (data: `(60.0, type 0, tanpa content)`), jadi evaluasi memakai `lastTime − 0,001`.
3. `chara` bawaan = `root.label` PSB (mis. `title_re_wk`); label dicari di `chara`, lalu di semua objek (menangani `chara` kosong/salah).
4. `animating` == `playing` (jalur non-emote hanya memakai `playing`).
5. `PlayFlagForce`=1 sebagai bit di `play()`; nilai konstanta lain tetap placeholder.
6. `cacheSize` diabaikan (tekstur terdekode bertahan sampai `unload`/`clearCache`).

## 3. Implementasi dan bukti
| Komponen | Status |
|---|---|
| `Scene`: parse berkas, indeks ikon `src/<grup>/<ikon>`, dekode RL lazy → BGRA premultiplied | host: `title_bg.mtn` parse 32 MB ≈ 16 ms; 9 ikon |
| `Playback`: select(chara,label), waktu frame, loop (`loopTime`/`lastTime`), penahanan akhir | host |
| `blitIcon`: bilinear (bagian dalam: bobot 8-bit; tepi: double), un-premultiply, `compositePixel` | **golden vs renderer Python (`motion_test.sh`)**: `sd302` 9 waktu = 0,000 (hampir translasi murni, bobot 0); **`title_bg` t=0/60/120/170 (skala/rotasi): selisih rata-rata 0,40 level, persentil 99,9 ≤ 2, piksel selisih>8 = 0 %** (versi double murni: 0,000; jalur integer ditukar demi ±20 % kecepatan) |
| `compositePixel` (tujuan beralpha) | **identik dengan Pillow `alpha_composite`: selisih 0 pada 400.000 pasangan acak** (`tests/tjs_host/composite_test.sh`) |
| Cache frame statis (render ke buffer transparan lalu composite) | host: identik dengan render langsung (selisih maks 0) |
| Render nyata `title_bg/title` t=0/60/120/170 | **gambar benar** (lampu panggung → 3 karakter); lihat catatan kinerja |
| Glue TJS (`ResourceManager`, `Player`) | cek sintaks lolos (`g++ -std=c++14 -fsyntax-only`, juga tanpa `-fpermissive -w`); uji bahasa TJS `t_motion_s19.tjs` di host tanpa galat; **belum build NDK/perangkat** |

**Kinerja (host x86 1 inti, -O2):** `title_bg/title` 1920×1080: ±50–150 ms per frame animasi (frame statis lewat cache: hanya composite). ASUMSI: ponsel lebih lambat/cepat tidak diketahui; animasi memakai waktu nyata sehingga lambat = fps rendah, bukan gerak melambat. Log `draw: ... N ms` mencatat waktu per frame (20 pertama, dan frame >150 ms hingga 10 kali). Kandidat optimasi bila perlu: jalur skala-saja tanpa rotasi, multi-thread per baris, NEON.

**Memori:** ikon terdekode bertahan (`title_bg.mtn`: 7 ikon besar ≈ 100 MB BGRA + 32 MB buffer berkas). `rm.clearCache()` membebaskan ikon terdekode.

## 4. Belum (tidak dikerjakan; jangan dianggap selesai)
- **Mask/stencil** (layer tipe 12, kunci `mask`): `collect` menggambar anak-anaknya tanpa masking → motion yang memakainya (mis. `sd302` `mask`, `title_re_wk`) bisa salah. `title_bg/title` sendiri tidak memakainya (data: tipe 0 dan 2, `bm=17` pada 6 frame).
- **Mode blend `bm`** (nilai 17 dipakai di `title_bg`; maknanya belum dipastikan; kini diperlakukan sebagai `alpha` biasa), **`color`** (tint, 7 frame di title), mesh/bezier, variable/parameter, `resolution` ≠ 1, `time` offset lanjutan.
- **EmotePlayer** (`.PSB` emote), **D3DAdaptor/SeparateLayerAdaptor**: tetap stub logging.
- **PSBFile** untuk `.pimg`/`.psb` (CG, thumbnail): belum ada; ASUMSI skrip game memakainya (belum terlihat di log).
- Akar masalah `SystemConfig.ShortCutInitialPadKeyMap` (void saat `keybinder.tjs` membacanya; callback `ShortCutInitialSetup` yang mengisinya belum jalan saat dibaca): **belum ditemukan**; patch `yuzu_default.tjs` (`%[]`) masih diperlukan untuk game ini. Bukan masalah plugin yang dapat dipastikan dari bytecode saja.
- Verifikasi di perangkat: APK harus dibangun ulang; kirim `krkr.console.log` dan cari `[motion]` (baris `ResourceManager.load`, `play:`, `draw:`).
