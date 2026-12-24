# Catatan format .mtn / .psb / .pimg / .pbd (terverifikasi pada berkas game ini)

Status: **terverifikasi** = diuji pada berkas nyata (title_bg.mtn, sd302.mtn, ev011a.pimg, thum_sd302.psb, title_bg0_logo.pbd).

## Kontainer PSB (.mtn .psb .pimg) -- terverifikasi
- Header: `PSB\0`, versi u16 (3 atau 4), flag enkripsi u16 (0 pada .mtn/.psb sampel; .pimg sampel punya flag 1 tetapi isi tetap terbaca).
  Bidang u32 sesudahnya: panjang header, offset nama, offset string, offset data string, offset chunk-offset,
  offset chunk-length, offset chunk-data, offset entri, (checksum); v4 menambah 3 offset "extra chunk".
- Array uint: `[tipe-hitung(0x0C+n)][hitung n byte][tipe-ukuran(0x0C+m)][nilai m byte]...`.
- **Nama kunci = double-array trie** (tiga array uint: base, check, simpul-daun). Untuk daun n: ulangi
  `induk = check[n]; karakter = n - base[induk]; n = induk` sampai n == 0; karakter pertama (0) adalah terminator; balik urutan.
- Nilai: 0x00/01 null, 02/03 bool, 04..0C integer 0..8 byte (bertanda), 0D..10 penanda ukuran array, 15..18 indeks string,
  19..1C resource, 1D/1E/1F float0/float/double, 20 array (offset relatif ke akhir array offset), 21 objek (id nama + offset),
  22..25 resource "extra".

## Tekstur ikon -- terverifikasi
- `compress: "RL"`: 4 byte/piksel, urutan **B,G,R,A** (= kata ARGB native TVP, little-endian). KOREKSI: versi awal catatan ini menulis RGBA; itu salah dan tertangkap lewat screenshot 1.3.9 (rompi oranye tampil biru). Kontrol: bit7 set -> ulang piksel berikutnya `(b&0x7f)+3` kali;
  bit7 bersih -> `b+1` piksel literal. Ukuran hasil selalu `lebar*tinggi*4` (27/27 ikon sd302, semua ikon title_bg).
- Ikon punya `originX/originY` (titik tumpu), `width`, `height`, `pixel` (resource).

## Struktur .mtn -- terverifikasi pada title_bg.mtn
- Akar: `screenSize{width,height,originX,originY}`, `source{<grup>{icon{<nama>{...}}}}`, `object{<nama>{motion{<label>{...}}}}`, `label`, `spec`.
- Motion: `layer[]` (pohon via `children`), `lastTime`, `loopTime` (-1 = tidak loop), `variable`, `parameter`, `priority`, `type`.
- Layer: `type` (0 = gambar, 2 = grup, 12 = mask), `label`, `visible`, `stencilType`, `frameList[]`, `children[]`.
- Frame: `time`, `type` (0 = tidak aktif/akhir, 2 = tahan, 3 = tween ke frame berikutnya), `content`.
- Content (hanya properti yang berubah): `src` ("src/<grup>/<ikon>" atau "layout" untuk grup), `coord[x,y,z]`, `zx`,`zy` (zoom),
  `angle` (derajat), `opa` (0..255), `ox`,`oy`, `color`, `bm` (mode blend), `mask` (bitmask properti), dan kurva easing
  `ccc` (coord), `zcc` (zoom), `acc` (angle/opa): `{x:[4], y:[4]}` = Bezier kubik, x = fraksi waktu, y = fraksi nilai.
- Properti yang tidak ada di content kembali ke bawaan (zoom 1, angle 0, opa 255, coord 0) -- terverifikasi lewat tween zoom 1.1 -> 1.
- Kanvas: titik asal koordinat = TENGAH layar (screenSize/2). Posisi piksel ikon p -> kanvas: `M * (p - (origin - ox/oy))`
  dengan `M = M_induk * T(coord) * R(angle) * S(zx,zy)`.
- Urutan gambar: urutan daftar = bawah -> atas (berbeda dari .pbd/.pimg).
- Satuan waktu: frame (lastTime 180 untuk intro judul).
- Uji mandiri: komposisi layer individual pada t=149.5 vs ikon pra-gabung `通常set` pada t=155 -> selisih rata-rata 0.38/255.

## Verifikasi terhadap game asli
- Frame akhir judul (t>=150) vs screenshot 1.3.9 (logo & menu dikecualikan): selisih rata-rata 4.87/255 (JPEG, resize); kanal tertukar: 24.89.
- Inti C++ (src/plugins/motion/MotionCore.h) vs renderer Python pada title_bg (t=0,40,80,120,149.5,170) dan sd302 (t=0,15,30,60): selisih 0.000.
- Catatan sampling: Pillow menginterpolasi RGBA dalam bentuk PREMULTIPLIED (RGBa) untuk resampling selain nearest. Engine harus melakukan hal yang sama
  (atau tepi siluet semi-transparan akan berhalo gelap/terang).

## Kontrak Motion.Player yang dipakai game (jalur non-D3D; dari bytecode system/affinesourcemotion.tjs)
- Buat: `new Motion.Player(resourceManager)`; `resourceManager.load(path)` mengembalikan objek ber-properti `metadata`.
- `play(label, Motion.PlayFlagForce)`, `progress(ms)`, `getMainTimelineLabelList()`, properti `motion` ('' = tidak ada), `animating`, `playing`, `skip()`, `pass()`, `skipToSync()`.
- Menggambar: `setDrawAffineTranslateMatrix(m11, m21, m12, m22, m14, m24)` lalu `draw(layer)`; `completionType`, `setColor`, `setCoord`, `setRotate`, `setScale`,
  `meshDivisionRatio`, `bustScale`, `hairScale`, `partsScale` (yang terakhir terutama untuk emote).
- `clear(layer, color)` dipanggil bila ada. Tujuan `draw` = Layer (mis. motionWorkLayer).

## Belum diimplementasikan / belum diverifikasi
- **Mask/stencil (layer tipe 12, `stencilType`) -- dibutuhkan oleh SD302 (layar tablet memotong isi)**; judul tidak membutuhkannya.
- Mode blend `bm` (nilai 17 dipakai; maknanya belum dipastikan), `color` (tint), stencil/mask (layer tipe 12), `variable`/`parameter`,
  timeline berlapis (main/diff), mesh/bezier patch, fisika (bust/hair/parts), emote.

## .pbd ("KBAD100") -- terverifikasi
- Mirip MessagePack; string UTF-16LE; integer little-endian. Array: [ {width,height}, layer... ]; layer {layerFilename,left,top,opacity,visible,...}.
  Layer PERTAMA = paling atas.


## Catatan S19 (dari `title_bg.mtn` dan `sd302.mtn` nyata)
- Akar `.mtn`: `id`, `label` (= objek bawaan / `chara` bawaan, mis. `title_re_wk`, `sd302_wk`), `metadata` (null pada keduanya), `object`, `screenSize{width,height,originX,originY}` (origin 0,0 — kanvas tetap berpusat di W/2,H/2), `source`, `spec`, `version`, `stereovisionProfile`.
- `title_bg.mtn`: objek `title_bg` (motion `title`, lastTime 180, loopTime -1) dan `title_re_wk` (`mask`, `normal`); 9 ikon RL, 7 berukuran >1000×1000; fitur pada frame: layer tipe 0/2/12, kunci `src ox oy coord opa angle bm color zx zy acc ccc zcc mask`, `bm=17` (6 frame), `color` (7).
- Frame pada `time == lastTime` adalah **penanda akhir tanpa `content`** (type 0). Motion statis (`normal`, lastTime 1) harus ditahan pada frame terakhir; `Playback::evalTime()` memakai `lastTime − 0,001` saat selesai.
- Ikon punya field `resolution` (1 di semua sampel); belum dipakai renderer.
- `.pimg` (CG) = PSB dengan resource `*.tlg` + `layers`, bukan motion; bukan dimuat oleh renderer ini.
- Satuan waktu = frame 60 fps (game: `ms × 60 / 1000`).

## Catatan S29: field "visible" pada layer
- Diabaikan oleh renderer. Semua title_bg*.mtn LimeLight menandai layer title_logo visible=0; versi trial juga menandai seluruh grup ilustrasi. Inferensi: tanda milik editor. Belum dicek pada .mtn Angelic Chaos.

## Catatan S30: parameter motion
- motion.parameter = [{id, rangeBegin, rangeEnd, division, discretization, enabled}]. Bila ada, frame layer dipilih oleh nilai variabel (Player.setVariable); animasi sub-motion di dalamnya tetap memakai waktu berjalan induk.
- Terlihat di title_bg*.mtn Angelic Chaos: logo/logo_sel, logomove_sel, logoflash_sel (language 0..3 = jp,en,cn,tw). Inferensi dari data.
