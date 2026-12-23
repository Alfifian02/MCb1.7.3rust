# Sesi S20 (2026-12-20) — performa + alat bantu; akar "tidak ada visual" BELUM ditemukan

Masukan: `KrkrForkLatest.zip`, `krkr_console.log` (27 sesi, UTF-16LE), `LLLpatch.xp3` (patch terjemahan), gejala dari pengguna
(OPPO A5i; satu game Yuzusoft: masuk judul, tidak ada visual, suara jarang), dan fakta: Arya menjalankan game Yuzusoft **lain** dengan baik, tetapi gagal pada game ini (berkas game-nya sudah dipatch khusus untuk fork).

## Temuan (terbukti dari berkas yang ada)
- `LLLpatch.xp3` = 101 berkas: `.pbd` (UI/layout, format KBAD100), `uitexts.toml`, `ctxfontprefs.toml`, PNG wajah suara. **Tidak ada skrip TJS.**
  `.pbd` dan `.toml` di dalamnya sama-sama berawalan `KBAD100\0` (serialisasi mirip MessagePack), bukan enkripsi.
- Patch TJS yang dipakai di log = `yuzu_default.tjs` di dalam `patch.xp3` (60.340 B, 875 baris; ada S17, S18a–d: shim `Scripts.foreach`, polyfill `hasProperty`,
  heartbeat `k2hbGet`, `k2selftest`). Ini lebih baru daripada `tests/game/zz_k2patch/` (S17, 38.650 B). `yuzu_default.tjs` yang diunggah terpisah (31.682 B)
  = berkas ASLI game (identik dengan `data.xp3/main\yuzu_default.tjs`), bukan yang dipatch. Tidak ada tag S19/S19b di berkas TJS mana pun;
  perubahan S19/S19b ada di engine (C++), dan baris `[miss]` di log membuktikan logger S19b ikut terkompilasi.
- Run terakhir (2026-12-03 08:51): sampai `title.ks:35`; hanya layer `primary` + `fore.base`; `[motion] draw` hanya dari uji `k2test`, bukan dari game.
  Ini sama dengan kesimpulan S19: UI judul tidak terbentuk; hook `title.init|start|logo|movie|loop` tidak ketemu definisinya.
- ±60 exception/run berasal dari probe `k2hbGet` sendiri (membaca member yang tidak ada), bukan dari game. **Koreksi:** `k2hbGet` SUDAH memakai
  try/catch (hasilnya "n/a"); yang membengkakkan log adalah engine yang mencetak dump VM tiap exception walau tertangkap. Perbaikan yang benar:
  kurangi dump di engine atau hentikan probe, bukan menambah try/catch.
- Boot: tabel auto-path dibangun ulang **27×** (total 4.407 ms, maks 606 ms) karena game memasang `.xp3` satu per satu sambil memeriksa `isExistentStorage`.
- Motion di perangkat: 270–470 ms per frame 1080p (3,5 fps). Perangkat: 8 inti, RAM 3,2 GB.
- Arya-core: adapter KRKR membungkus KRKRSDL3 (`UPSTREAM.md`), bukan mesin Rust. Menukar core = membuang plugin hasil rekonstruksimu. (Kloning KRKRSDL3 untuk memeriksa dukungan motion gagal: akses ditolak, jadi **tidak diperiksa**.)

## Perubahan kode
1. `src/core/base/StorageIntf.cpp` — `TVPAddAutoPath` kini menambah entri baru secara bertahap bila tabel sudah terbangun
   (`TVPScanAutoPathEntry`, dipisah dari `TVPRebuildAutoPathTable`). `tTJSHashTable::Add` menimpa kunci yang sama (yang terakhir menang) dan
   entri baru selalu ditambahkan di akhir daftar, jadi hasilnya sama dengan rebuild penuh. Gagal apa pun → kembali ke perilaku lama
   (kosongkan + bangun lazy). Cache pencarian dikosongkan karena nama bisa tertimpa. Log baru: `(info) Auto Path Table extended: +N file(s) ...`.
   Harapan: 27 rebuild → 1 penuh + 26 tambahan. **Belum diukur di perangkat.**
2. `src/plugins/motion/MotionRender.h` — loop `blitIcon` dipisah jadi `blitIconRows` (isi loop tidak diubah) + penjadwal multi-thread
   (chunk 16 baris, `std::atomic`). Awal `min(inti, 4)`; `motion::setRenderThreads(n)` mengubahnya. bbox kecil tetap satu thread.
   Gagal membuat thread → thread yang ada menyelesaikan semua baris.

## Bukti
- `tests/tjs_host/blit_parallel_test.sh` (baru, tanpa berkas game): 301 kasus acak (skala, rotasi, flip, di luar layar, opacity, pitch ≠ lebar×4,
  thread 1/2/3/4/8) → `memcmp` identik dengan `blitIcon` S19 dan jumlah piksel sama; lulus di ASan+UBSan dan ThreadSanitizer; sintaks C++11/C++14 OK.
- `StorageIntf.cpp`, `motionplayer_stub.cpp`, `motion_test.cpp`, `motion_fuzz.cpp` lolos `g++ -fsyntax-only` terhadap header fork.
- Sandbox ini hanya 1 inti: **percepatan multi-thread tidak bisa diukur di sini** (53 ms di semua jumlah thread). Angka nyata harus dari log `[motion] draw: ... ms` di perangkat.

## TIDAK terbukti
- Apa pun di perangkat; build NDK/link; percepatan nyata; bahwa rebuild auto-path berkurang ke 1.
- Penyebab layar tanpa visual. Butuh skrip game (lihat langkah berikut).

## Alat baru
- `script/xp3pull.py FOLDER_GAME keluaran.zip` — mengambil hanya `.tjs/.ks/.toml/.csv/.pbd/...` (≤ 2 MB per berkas) dari semua `.xp3`, tanpa gambar/audio. Diuji pada `LLLpatch.xp3` dan `zz_k2patch.xp3`.

## Langkah berikut
1. Jalankan `xp3pull.py` pada folder game, kirim zip-nya (kecil) bersama `yuzu_default.tjs` terbaru yang dipakai di log.
2. Cari definisi `syshook` `title.*` dan alur `.pbd`/`.pimg` UI; setelah itu baru perbaikan visual.
3. ~~Uji game tanpa patch di Arya~~ — **dibatalkan.** Pengguna sudah menyatakan: berkas game yang dipegang sudah diubah khusus untuk fork
   Kirikiroid2, Arya gagal menjalankannya, dan fork juga belum berhasil menampilkannya. Jadi kegagalan Arya pada game ini **bukan bukti**
   apa pun tentang dukungan motion KRKRSDL3, dan perbandingan dengan game tanpa patch tidak tersedia. (Arya berhasil pada game Yuzusoft
   lain; itu tidak menjawab apakah motion didukung.)

## Tambahan (analisis `skrip.zip`, 694 berkas dari 8 arsip)
- **Urutan muat XP3 (log 08:51):** `data, video, bgm, fgimage, bgimage, scn, image, voice, evimage, uipsd, evimage2, voice2, patch, patch2, lllpatch`.
  Entri yang terakhir menang → `lllpatch.xp3` mengalahkan `patch.xp3`. Nama kembar: 115. `LLLpatch` menimpa ±88 `.pbd` UI (`title_jp`, `quickmenu`, `window`, `option_*`, ...);
  `patch.xp3` menimpa `uimain/uistand/uitext/default/yuzu_default/envinit/kagenvironment.tjs`; `patch2.xp3` menimpa `backlog/custom/rendermsgwin.tjs`.
- **Koreksi hipotesis S19 ("hook `title.*` tidak terdaftar"):** hook ADA. `title.start` didaftarkan `main\uiextra.tjs` (`SystemHook.add`, hanya mereset mode suara),
  `title.logo` di `sysscn\exroll.tjs` (TIDAK dimuat di run terakhir), `title.loop`/`title.game`/`first.logo` di `main\custom.ks` (`addSysHook`).
  `title.init`/`title.movie` memang tidak punya penangan. Jadi UI judul tidak dibangun lewat hook-hook itu.
- **Petunjuk baru (belum terbukti):** UI dibangun `system\uiloader.tjs` → `getExistFileNameAutoExtFill(nama,'pbd')` → **`Scripts.loadDataPack(berkas)`** (dipanggil juga oleh
  `psdlayer`, `mainwindow`, `uistand`, `voice`, `voicemode`, `gridchain`). Fungsi itu **tidak ada** di source fork (`Scripts` hanya punya execStorage/evalStorage/compileStorage/exec/eval/dump/
  getTraceString/dumpStringHeap/setCallMissing/getClassNames/getObjectKeys/getObjectCount/foreach) dan tidak ada di `apk_only_identifiers.tsv`. Log tidak mencatat exception terkait (bisa tertelan try/catch).
- **Dua format `.pbd`:** UI asli di `uipsd.xp3`/`image.xp3` = `TJS/ns0` (59+10), `fgimage`/`patch.xp3` sebagian `TJS/4s0`; `LLLpatch.xp3` = `KBAD100` (88 berkas) dengan NAMA SAMA
  (mis. `title_jp.pbd`: asli 25.990 B, LLLpatch 14.530 B). `Dictionary.loadStruct` di fork membaca biner via `tTJSBinarySerializer`; pembaca `KBAD100` hanya ada untuk gambar (`LoadPBD.cpp`).
- **Uji murah:** (1) ganti nama `lllpatch.xp3` sementara → bila UI Jepang muncul, masalahnya format/penanganan `KBAD100`; (2) tambah probe `typeof Scripts.loadDataPack` di `yuzu_default.tjs`.
- Alat: `script/xp3get.py patch.xp3 nama.tjs -o folder` (ambil berkas tertentu; `--list` untuk daftar isi).

## Tambahan 2 — probe S20a + referensi Arya
- `patch_S20a/yuzu_default.tjs` = `patch.xp3/yuzu_default.tjs` (S17–S18d) + blok `[k2-S20a]` di awal: mencatat `typeof Scripts.loadDataPack`, membungkus fungsi itu untuk mencatat
  berkas `.pbd` yang diminta game (maks 60 baris), dan mencatat arsip asal `title_jp/quickmenu/window.pbd` (`Storages.getPlacedPath`). Log berawalan `[k2probe] S20`.
  Bila `loadDataPack` tidak ada: stub melempar exception yang sama (`Member "loadDataPack" does not exist`); beda hanya untuk kode yang mengecek `typeof` lebih dulu.
- `patch_S20a/patch_append0.xp3` = XP3 kecil (13.798 B) berisi berkas itu, dibuat `script/xp3make.py`. Diperkirakan dimuat setelah `patch.xp3`/`patch2.xp3` dan sebelum `lllpatch.xp3`
  (game memeriksa `patch_append0..99.xp3`; `lllpatch.xp3` dimuat setelahnya). Belum diuji di perangkat: jika baris `[k2probe] S20` tidak muncul, arsip ini tidak dimuat.
- Bukti: blok diuji di mesin TJS2 repo (`tests/tjs_host/work/runner`) pada 3 skenario (loadDataPack ada / tidak ada / melempar) dan seluruh berkas lolos pemeriksaan sintaks (uji negatif terdeteksi).
  Tiruan di runner tidak sama dengan `Scripts` asli; `typeof` anggota native yang hilang di engine asli diasumsikan sama seperti pada shim `Scripts.foreach` milikmu.
- **Referensi Arya (dibaca):** Arya/Arya-core tidak punya kode `loadDataPack`, `KBAD100`, `TJS/ns0` atau `.pbd` (grep kosong). Jalur KRKR-nya ±1.100 baris Rust + glue C++ di atas KRKRSDL3 (`KRKRSDL3_SOURCE_DIR` wajib);
  README menyatakan plugin `.dll`/`.tpm` Windows belum selesai, terverifikasi hanya pada satu game KAG 3.32/Kirikiri 2.32.2. Jadi Arya tidak menjawab soal UI game ini.
  Yang berguna: `crates/art3m1s-emote` (±5.800 baris Rust: `psb.rs`, `motion.rs`, `player.rs`, `render.rs`) — parser PSB v2–v4, mesh/bezier, stencil mask, blend mode, `meshSyncChild`;
  README-nya menyebut dicocokkan dengan plugin `emoteplayer` milik KRKRSDL3. Rujukan untuk renderer motion nanti (kompatibilitas `.mtn` Yuzusoft belum diperiksa).
  Klon KRKRSDL3 (`github.com/krkrsdl3/krkrsdl3`) gagal (meminta login), jadi implementasi `loadDataPack` di sana tidak terbaca.

## Tambahan 3 — hasil log probe S20a (`krkr_console_1.log`, run 2026-12-?? 06:00) dan probe S20b
**Terbukti dari log:**
- `patch_append0.xp3` DIMUAT (baris `[k2probe] S20` muncul) → mekanisme pemasangan lewat arsip kecil berfungsi.
- `typeof Scripts.loadDataPack = Object`: fungsi itu **ada** di fork (hipotesis "tidak ada" salah). Pemanggilan UI sukses (`touchuibar, quickmenu, autoskipmark_pos/img, bgmtitle, chapter, voicebar, phonechat, dialog_jp`), semua mengembalikan Object.
  Implementasinya tidak ada di `src/` (kemungkinan di `patch.tjs` lepas milik rilis "alyaa ver" — `patch.tjs(1)[messageBox]` muncul di trace — atau pustaka prebuilt). **Perlu `patch.tjs`.**
- `lllpatch.xp3` TIDAK dimuat di run ini (`title_jp.pbd` → `uipsd.xp3`), jadi uji "tanpa LLLpatch" sudah terjadi: layar tetap kosong → format `KBAD100`/LLLpatch BUKAN penyebab.
- Game berhenti di `title.ks:35` (`*wait [s]`); hanya layer `primary` dan `fore.base` (px=00000000). `title_jp.pbd` tidak pernah diminta lewat `loadDataPack`.
- Layar judul dibangun oleh hook `title.loop` → `custom.ks:*title_first` → `*title_common` → `[title_bg]`/`[title_logo]` (custom.ks baris 48, 205-245). title.ks baris 32 menjalankan hook itu, tetapi eksekusi tidak melompat.
- **Bug nyata kedua:** `Scripts.saveDataPack` **tidak ada** → `saveSystemVariables失敗 : Member "saveDataPack" does not exist` (mis. `datavc.ksd`, juga `mainwindow/gridchain/uistand`).
  Data sistem (pengaturan, flag baca) tidak pernah tersimpan. Pemanggil: `saveDataPack(berkas, data, opsi)` (opsi mis. `%[compress:1]`), lalu diverifikasi `loadDataPack(berkas)` (`kag.trySafeSaveStruct`).
- 60 exception probe `k2hbGet` (tertangkap) masih ada; 2 exception lain berasal dari `saveDataPack`.

**Probe S20b (belum dijalankan):** mencatat apakah hook `first.*`/`title.*` terdaftar (hb#2 dan hb#6), membungkus `SystemHook._exec` untuk mencatat tiap pemanggilan hook `first.*`/`title.*`
(terdefinisi? berapa entri? tipe entri), dan mencatat `findConfigFiles('custom.ks')`. Diuji pada mock di mesin TJS2 repo + sintaks seluruh berkas.
**Cara baca hasilnya:** `title.loop=tidak` → `custom.ks` tidak berjalan/hook tidak terdaftar; `title.loop=ya` tetapi `_exec(title.loop)` tidak tercatat → hook tidak dijalankan;
tercatat dan `entri=1 [Object]` tetapi layar tetap kosong → lompatan/`insertTag` yang gagal.

## Tambahan 4 — AKAR MASALAH layar kosong: `[emb escape=false ...]` (log `krkr_console_7b3c59.log`)
**Bukti dari log:** probe S20b → `first.init=ya`, tetapi `first.logo=tidak`, `title.loop=tidak`, `title.game=tidak` (semua didaftarkan `custom.ks`), padahal
`custom.ks ada=1` dan `findConfigFiles('custom.ks').count=1`. Jadi `custom.ks` ditemukan tetapi TIDAK dijalankan.
**Penyebab:** `first.ks` memuat `custom.ks`, `macro.ks`, `version.ks` dan makro sistem lewat `[emb escape=false exp="createCallConfigFile('custom.ks')"]` /
`[emb escape=false exp="SystemConfig.systemMacroTexts.join('')"]`. `createCallConfigFile` menghasilkan teks `[call storage='custom.ks']`. `emb` bawaan `KAGParser.cpp`
SELALU menggandakan `[` → `[[` dan tidak mengenal atribut `escape` (ekstensi Yuzu), sehingga teks itu hanya tampil sebagai teks. Akibatnya `custom.ks` (hook `title.loop` → `*title_first` → `[title_bg]`/`[title_logo]`),
`macro.ks` dan seluruh makro sistem tidak pernah berjalan: game berhenti di `title.ks:35` dengan layer kosong.
**Perbaikan:** `src/core/utils/KAGEmbed.h` (baru) + `KAGParser.cpp`: `escape=false|0|no|off` → sisipkan mentah; tanpa atribut / `true` → perilaku lama persis.
**Bukti:** `tests/tjs_host/kag_emb_test.sh` — 12.002 kasus acak: `escape=true` identik dengan kode inline lama (salinan verbatim), `escape=false` = awalan + teks mentah + sisa baris (+ `\`); `KAGParser.cpp` lolos `g++ -fsyntax-only`.
**Belum terbukti:** build NDK, dan bahwa layar judul benar-benar muncul. Harapan di log berikutnya (pasang ulang APK; `patch_append0.xp3` S20b boleh tetap): `first.logo=ya title.loop=ya title.game=ya`.
**Masih ada (tidak diubah):** native yang dipanggil `patch.tjs`/skrip game tetapi tidak ada di `src/`: `Scripts.saveDataPack` (mengembalikan Octet, dipakai `voicemode/gridchain/mainwindow/uistand`),
`Storages.saveOctet`, `Storages.deleteFile`, `Storages.truncateFile`, `Storages.copyFileNoNormalize`, `Scripts.makeDataPackThumb` (+ fungsi Squirrel `execSQ/forkSQ/...`, tidak dipakai game ini).
`patch.tjs` mendefinisikan `Scripts.loadDataPack` sendiri (`Dictionary.loadStruct` → `Array.loadStruct` → `evalStorage`); `Dictionary.saveStruct(…,"b")` di fork menulis header `KBAD100`.

## Tambahan 5 — log `krkr_console_4c141e.log` (setelah perbaikan `emb`): intro MULAI, lalu error di custom.ks:117
**Kemajuan terbukti:** `first.logo=ya title.loop=ya title.game=ya` (hook terdaftar → `custom.ks` berjalan); layar ATTENTION tampil; `[ev storage=yuzulogo.mtn ...]` memuat motion
(`yuzulogo.mtn` 311.719 B, 14 ikon), `Motion.Player` dipakai game, draw 22–40 ms/frame; kegagalan `perintah=…` tidak ada (`gagal=0`).
**Error:** `custom.ks(117)` → `affinesourcemotion.tjs: _getOptions`, VM ip=225 `gpd %-4.count` dengan `%-4=(void)`: `_player.variableKeys` mengembalikan void
(stub: properti "log saja"). Game memakainya untuk menyimpan opsi `ev` (`variables[key] = _player.getVariable(key)`). Dialog "致命的なエラー" lalu logo sisa/`white syslay`
(`custom.ks:102/127/139`, zorder 30) tidak dihapus → layar putih (dugaan: sisa layer putih akibat urutan logo terhenti).
**Perbaikan:** `motionplayer_stub.cpp` — `Motion.Player.variableKeys` kini getter tulis-tangan yang mengembalikan Array (kosong bila belum di-set). `g++ -fsyntax-only` lolos. EmotePlayer tetap generik.
**Belum terbukti:** build NDK; bahwa logo lanjut ke `m2logo.mtn` → `*caution` → judul. Risiko berikutnya (member Player yang dipakai `affinesourcemotion.tjs` tetapi masih "log saja" → void):
`getPlayingTimelineInfoList` (cabang emote), `getVariable/setVariable`, `getTimelinePlaying`, `getMainTimelineLabelList`, `getLoopTimeline`, `serialize/unserialize`, `setColor`, `tickCount/speed/outline`.
Catatan: baris `k2test` motion `title_bg` di log berasal dari uji `k2selftest` milik patch, bukan dari game; draw 1080p penuh masih 164–246 ms/frame.

## Tambahan 6 — judul tampil (log `krkr_console_d9427f.log` + 4 foto): posisi bergeser & warna tertukar
**Kemajuan:** intro Yuzusoft → m2cheeseware → ATTENTION → judul dengan menu → System Setting tampil. UI Jepang memang sengaja dibiarkan.
**Masalah 1 — posisi (gambar mojok kanan-bawah):** `pr_draw` memakai `root = M(game) * Translate(W/2,H/2)` ("ASUMSI 1"). Log menunjukkan game mengirim
`setDrawAffineTranslateMatrix(1,0,0,1,960,540)` untuk layer 1920x1080 → matriks game SUDAH memuat translasi ke tengah; penambahan W/2,H/2 menggeser +(960,540).
Logo Yuzusoft di foto 1 terlihat hanya sebagian di pojok kanan-bawah (pusatnya di ±(1920,1080)), sesuai.
**Perbaikan:** bila `matSet` → pakai matriks game apa adanya; bila tidak pernah di-set → default `Translate(W/2,H/2)` (perilaku lama).
**Masalah 2 — warna:** kulit/gitar biru-cyan (foto 2) vs oranye/merah (foto 4) = R dan B tertukar. `Scene::icon()` menganggap hasil `rlDecode` berurutan B,G,R,A, padahal
data piksel PSB R,G,B,A. **Perbaikan:** tukar byte 0 dan 2 saat dekode (sebelum premultiply). `tests/tjs_host/psbref/mtnref.py` (referensi Python) diubah dari `'raw','BGRA'` ke `'RGBA'` agar konsisten.
**Bukti:** `blit_parallel_test.sh` tetap lulus (301 kasus, ASan/UBSan/TSan); `motionplayer_stub.cpp`, `motion_test.cpp`, `motion_fuzz.cpp` lolos sintaks. Perbandingan numerik terhadap
`motion_compare.py` TIDAK dijalankan (butuh berkas `.mtn` game). **Belum terbukti di perangkat.**
**Catatan:** (a) `k2selftest` di patch memanggil `setDrawAffineTranslateMatrix(1,0,0,1,0,0)` → sekarang titik asal di pojok kiri-atas; nilai piksel uji berubah, bukan bug.
(b) Offset persis `title_bg` tidak tercatat di log (pencatatan draw dibatasi); animasi `title` mungkin memang mulai dari posisi/zoom berbeda — bandingkan setelah perbaikan.
(c) Satu exception tertangkap `voiceeffect.tjs: Verb` → `WaveSoundBuffer.StkFreeVerb` tidak ada (efek gema suara); tidak menghalangi, belum diperbaiki.
(d) Draw 1080p penuh masih 164–246 ms/frame (logo 18–40 ms).

## Tambahan 7 — judul tampil dengan warna benar; laporan: logo judul/efek teks hilang, tombol load, PSBFile, logo M2, daun (logs `02da11`, `741e25`)
**Terbukti:** warna dan posisi benar setelah S20 (foto pengguna). Judul + menu + System Setting tampil.
- **Error `Member "PSBFile" does not exist` (start.ks:21):** `system\storagedata.tjs` → `StorageData` memuat skenario `<nama>.ks.scn` lewat
  `if (typeof PSBFile != "Object") Plugins.link("psbfile.dll"); data = new PSBFile(storage); data.root.scenes ...` (juga `root.hash`; tiap scene punya `label` dan `jumplabels`).
  `Plugins.link` tidak gagal tetapi kelasnya tidak ada. **Perbaikan:** `src/plugins/psbfile_stub.cpp` (kelas global `PSBFile`: `new PSBFile([storage])`, `load(storage)`→bool, `root`→pohon
  Dictionary/Array/String/int/real/Octet, cache; membuka pembungkus `mdf\0`+zlib) + `motion/PsbToTjs.h` (konverter). CMake mengambil `*.cpp` otomatis.
  **Bukti:** `psbtotjs_test.sh` (12 pemeriksaan: tipe, int64, UTF-8 Jepang, Dictionary/Array bersarang, batas kedalaman 100) lulus di mesin TJS2 repo; `psbfile_stub.cpp` lolos sintaks.
  **Belum terbukti:** parsing berkas `.scn` NYATA dan bentuk `root.scenes[i].label/jumplabels` — butuh satu contoh `.scn`.
- **Logo judul dan latar tombol/efek teks hilang (dugaan kuat):** `system\psdlayer.tjs: loadPIMG` memakai `p = new PSBFile(); p.load(storage); p.root.layers[i]` lalu menamai tiap layer
  **`psb://<nama pimg lowercase>/<layer_id>.tlg`** dan mengisinya via `Layer.loadImages` → butuh **media penyimpanan `psb://`** (belum ada di fork) yang menyajikan piksel layer sebagai gambar yang
  dikenali loader `.tlg`. Belum diimplementasi; butuh contoh `.pimg` nyata (mis. `title*.pimg`) untuk memastikan field layer (`layer_id`, `width/height/left/top`, format piksel).
- **Daun logo bergerak ke arah salah lalu "benar" saat diam:** interpolasi keyframe di `MotionCore.h::frameState` hanya tahu `type==3` (kurva `ccc/zcc/acc`); tipe frame lain dianggap tahan (hold).
  Saat animasi selesai nilai = keyframe terakhir sehingga tampak benar. Butuh `yuzulogo.mtn` (311 KB) untuk melihat tipe frame/kurva yang dipakai daun.
- **Logo M2 tidak muncul:** `m2logo.mtn` (canvas 640x480, 38 ikon) dimuat, tetapi pencatatan draw dibatasi sehingga tidak terlihat apakah digambar; kemungkinan fitur yang belum ada (mask/blend/`color`).
  Butuh `m2logo.mtn` (103 KB).
- **Garis ungu menyisip:** belum diselidiki (dugaan: mask/stencil atau blend yang belum didukung). Tombol "つづきから" abu-abu: belum ditelusuri; log kedua sesi tidak berisi error penyimpanan
  (tidak ada aksi simpan); `Scripts.saveDataPack` tetap hilang.
- Alat: `script/xp3get.py FOLDER_GAME "pola" ... -o keluaran` kini mencari di SEMUA `.xp3` dalam folder, mendukung `*` dan `?`.

## Tambahan 8 — sampel nyata (`sampel.zip`: yuzulogo.mtn, m2logo.mtn, 4 salinan .ks.scn; `title*.pimg` tidak ada)
**PSBFile diverifikasi pada `.scn` nyata (1,8 MB, 361.754 simpul):** pohon hasil `psb::File` + `PsbToTjs` IDENTIK (md5 bentuk kanonik) dengan pembaca Python untuk ke-6 berkas.
`root` = {hash, name, outlines, scenes[4]}; scene = {firstLine, label, lines, nexts, postevals, spCount, title, version}. Konversi ±1,0 s di sandbox (-O0); di perangkat belum diukur.
**Bug parser (diperbaiki):** `.scn` terjemahan (patch2 / LLL) gagal `tipe ukuran`: array uint berelemen 0 byte (tipe 0x0C). `MotionCore.h::uarr` kini menerima ukuran 0..8.
**Daun logo (diperbaiki):** tanda `ox/oy` terbalik. Titik tumpu = (originX+ox, originY+oy), bukan (originX-ox, originY-oy). Bukti: daun animasi saat diam (t=204) vs logo statis
(t=215) selisih (-183,-42) px sebelum, ≤1 px sesudah. Lapisan ber-ox/oy=0 tidak terpengaruh. Render bingkai menunjukkan daun berayun dari tangkai kanan.
**Logo M2 (diperbaiki sebagian):** `dekode RL gagal` pada ikon berpalet 8-bit (dan 2 ikon tanpa kompresi). Kini didukung; logo M2 tergambar. MASIH SALAH: garis hitam & pita merah
meluber — berkas memakai layer `clip` (type 7, `str_clip`) dan mask (`inheritMask`) yang belum didukung.
**Warna — koreksi penjelasan:** perilaku (tukar R/B) benar di perangkat, tetapi kemungkinan data PSB B,G,R,A dan layer perangkat membaca R,G,B,A (bukan data PSB R,G,B,A seperti ditulis
di Tambahan 6). Komentar, penulis `motion_test.cpp`, dan `mtnref.py` diselaraskan.
**Bukti:** `motion_test` (ASan/UBSan) vs `motion_compare.py` pada berkas nyata: yuzulogo t=90..215 dan m2logo t=20..90 semua OK (selisih rata-rata ≤0,035);
`blit_parallel_test`, `motion_fuzz`, `psbtotjs_test` lulus; stub lolos sintaks. **Belum terbukti:** build NDK dan tampilan di perangkat.
**Berikutnya:** `psb://` untuk `.pimg` (logo judul, latar tombol) — perlu daftar nama `.pimg` di game; clip/mask; `Scripts.saveDataPack`.

## Tambahan 9 — tambalan patch game dipindahkan ke engine (disetujui pengguna)
| Tambalan di `patch.xp3/yuzu_default.tjs` | Keputusan |
|---|---|
| S18a shim `Scripts.foreach` | DIBUANG: native `ScriptsForeach.h` sudah benar (`foreach_test.sh` T1-T6 lulus) |
| S18b `hasProperty(name)` | ke engine: `base/ScriptsHasProperty.h` + `ScriptMgnIntf.cpp` |
| S17 `ShortCutInitialPadKeyMap=%[]`, `ShortCutProceedingKeyList=[]`, `ShortCutInitialCustomizedKeysTable=%[]` | engine: `Dictionary.assign/assignStruct` dan `Array.assign/assignStruct` menerima sumber void = sumber kosong (hasil sama dgn tambalan). Menyimpang dari TJS asli yang melempar; tipe non-objek lain tetap ditolak |
| S17e `setMessageHook` kosong | tidak dipindahkan: `windowEx_shim.cpp` sudah menyediakan; uji bersih akan memastikan (exgamepad.tjs) |
| S17/S18c/S18d/S20 probe & uji mandiri | dibuang |
**Bukti:** `engine_shims_test.sh` (kelas, dictionary, assign void, assign normal, tipe int tetap ditolak) lulus; `ScriptMgnIntf.cpp` lolos sintaks. Belum diuji di perangkat.
**Uji bersih:** `bersih/patch_append0.xp3` = `yuzu_default.tjs` ASLI (identik `data.xp3/main\yuzu_default.tjs`), menimpa versi bertambalan di `patch.xp3`. Hapus `zz_k2patch.xp3`.
**Koreksi:** `daftar_pimg.txt` → semua `.pimg` adalah CG (`evimage`, `evimage2`, 3 di `patch.xp3`), BUKAN UI. Dugaan "logo judul/efek tombol butuh `psb://`" (Tambahan 7) salah untuk judul.
`psb://` tetap diperlukan untuk CG adegan. Sumber logo judul (`[title_logo show]`) belum diketahui.

## Tambahan 10 — masuk permainan + quicksave bisa dimuat (log `krkr_console_b3a524.log`)
- **`Member "TextRenderBase" does not exist`** (textrender.tjs): teks cerita tidak tampil. Sumber plugin tidak tersedia publik -> ditulis: `textrender_stub.cpp` + `textrender/TextLayout.h`.
  API dari bytecode: setRenderSize/setOption/setDefault/clear/render/done/getCharacters/renderLeft..Bottom, callback onGetTextWidth/onFontChange. Teks `.scn` yang diperiksa hanya memakai `%n;`/`%n2;`.
  Pembungkusan per kata (teks terjemahan) + kinsoku. **Asumsi:** argumen render selain teks diabaikan; nama kunci default; bentuk ruby; `graph`/link belum ada.
  Bukti: `textlayout_test.sh` 17 pemeriksaan (ASan/UBSan, 20.000 input rusak); kelas native hanya lolos sintaks (BELUM diuji jalan).
- **`Not supported media type "psb"`** (CG `ev401a.pimg`): media `psb://` di `psbfile_stub.cpp` menyajikan resource `<id>.tlg` dari akar PSB (cache 4 berkas). **Asumsi struktur, belum diuji pada .pimg nyata.**
- **Motion patah-patah:** log median 52 ms/frame (1080p), maks 230 ms. Ditambah jalur cepat translasi bulat di `MotionRender.h` (bit-identik, 361 kasus; host: 43,9 -> 2,7 ms untuk ikon layar penuh).
  Hanya menolong lapisan tanpa skala/rotasi/pecahan; dampak di perangkat belum diukur.
- Belum ditangani: tombol load di judul, garis ungu, efek teks menu judul, `Scripts.saveDataPack`, clip/mask.

## S21 — TextRenderBase dilengkapi (dipindai dari semua skrip pemakai)
- Ditambah: fontScale, vertical, default{Face,FontSize,LineSpacing,RubySize,ChColor,Align,Valign}, setFont, resetFont, resetStyle, newline, calcShowCount, getKeyWait, renderOver/Count/Delay/Text; per karakter `delay`, `cw`, `vertical`.
- Uji host: `tests/tjs_host/textrender_real_test.sh textrender.tjs langrender.tjs` (bytecode asli, ncbind TIRUAN) LULUS. Jalur MsgwinRender (rendermsgwin) dan backlog asli TIDAK diuji.
- Asumsi: diff = ms/huruf; all = total ms; valign -1/0/1. Belum: tulis vertikal, tunggu-klik di tengah teks (getKeyWait selalu kosong), link, graph.

## S23
- LayerIntf.cpp LoadImages: "dummy_colorpicker" yang tidak ada diganti gambar transparan (jalur cadangan hsvcpick tanpa GdiPlus). Pemilih warna HSV sendiri belum ada. Belum diuji di perangkat.
