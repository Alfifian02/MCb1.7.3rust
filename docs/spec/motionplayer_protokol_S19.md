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


## 5. Hasil di perangkat (log 2026-12-02 17:58; APK dikompilasi Dec 2 2026 10:54 = membawa kode S19)
**Terbukti di perangkat** (`krkr_console_1.log`, `uji_log.txt`):
- `Plugins.link('windowEx.dll')` + `Window.getNotificationNum('SYSKEYDOWN') == 0x104`, `getNotificationName(0x100)=='KEYDOWN'`: lulus. `keybinder.tjs` dimuat **tanpa galat** (galat ip 220 hilang) → shim windowEx bekerja pada game nyata.
- `ResourceManager.load/unload/clearCache` ada pada instance (bug `TJS_STATICMEMBER` hilang); `load` berkas tak ada melempar.
- Pipeline penuh `title_bg.mtn` (uji `k2test` dan `t_motion_s19`): `load` 32.404.171 byte (baca 453 ms, parse 7 ms; 9 ikon, canvas 1920×1080, label `title_re_wk`) → `chara=title_bg` + `play('title')` (`lastTime=180 loopTime=-1`) → `progress` → `draw`: **lulus**; `playing` false setelah melewati `lastTime`, `motion` tetap `title`, jalur cache dan `stop()` benar; 576 dari 576 titik sampel tidak transparan.
- Suite uji: PASS=266 FAIL=12. Kegagalan Motion/windowEx yang tersisa **bukan cacat implementasi**: (a) `rm.load("uji.mtn")` dan `Player.play()/draw()/setDrawAffineTranslateMatrix()` tanpa argumen — uji lama berasumsi stub; kini melempar dengan benar → uji diperbarui (S19b); (b) `Window.registerExEvent` dkk pada `T_WIN` — jendela dibuat harness sebelum link, anggota instance hanya disalin saat `new` → uji kini memakai `new Window()` setelah link. 8 kegagalan lain (`PngOctet`, `TLG5`, `layerExSaveB`) sudah ada sebelum S19 dan terpisah dari Motion (tersisa: `startSaveLayerImage` pada `T_WIN` — kemungkinan sebab yang sama dengan (b); belum diperiksa).

**Kinerja di perangkat — masalah nyata:** `draw` 1920×1080 = **406 ms (t=0, termasuk dekode ikon pertama), 283–284 ms per frame (t=60, t=170)** ≈ 3,5 fps; di host x86 hanya 50–150 ms. Animasi memakai waktu nyata (frame terlewat, bukan gerak melambat) tetapi intro 3 detik hanya akan menampilkan ±10 frame. Frame statis lewat cache (lihat `[cache]` di log `draw:`) — belum terlihat karena game belum memanggil. → 5.9m-n kini dibutuhkan, bukan opsional.

**BELUM terbukti / temuan baru:**
- **Game sendiri tidak pernah memanggil `Motion.Player`/`ResourceManager.load`.** Di log game hanya `ResourceManager.<new>(<object>, 20971520)`; pemanggilan `load/play/draw` di log berasal dari uji `k2test` (patch). Jadi ASUMSI protokol (matriks × Translate(W/2,H/2), dll.) **masih belum diuji oleh game sungguhan**: uji hanya mengirim matriks identitas.
- Penyebab: **UI judul tidak terbentuk sama sekali** (bukan hanya latar motion): layar hitam tanpa logo/tombol (tangkapan layar S19 dan tangkapan layar pertama). Game mencapai `title.ks:35` (`*wait`, `[s]`; konduktor berhenti) setelah `first.ks` → `sysjump to title`; hanya layer `primary` dan `fore.base` yang ada (probe `L ...`). `title.ks` memanggil `[syshook name="title.init|start|logo|movie|loop"]`; hook ini **tidak didaftarkan** di `system.tjs`, `override.tjs`, `uimain.tjs`, `uistand.tjs`, `mainwindow.tjs` (diperiksa: hanya `loadinit.start`, `first.init`, `execdialog.start`, `emerinit.start`, `dialog.done`, `back`, `change`, `exchview.leave`). Definisinya ada di berkas lain yang belum dimiliki; `envinit.tjs` mengonfirmasi game memakai `title_bg0 = { storage:"title_bg.mtn", chara:"title_bg", motion:"title", altStorage:"title_bg0_logo.pbd" }`. Langkah: `script/k2_cari_hook.sh` (cari menurut isi) dan pencatat `[miss]` di engine (lihat [`diagnostik_storage_miss.md`](diagnostik_storage_miss.md)).
- Perbaikan sampingan S19b: `setClearColor`, `captureCanvas`, `unloadUnusedTextures`, `canvasCaptureEnabled`, `clearEnabled` terbukti anggota `D3DAdaptor` (galat `motionD3DAdaptor` ip 76 di log; terpicu probe yang menyentuh `kag.motionD3DAdaptor`; jalur D3D tidak aktif karena `getD3DAvailable()==0`), bukan `ResourceManager`; dipindah.
