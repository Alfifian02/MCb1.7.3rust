# windowEx.dll — shim lintas platform di engine (S19)

Berkas: `src/plugins/windowEx_shim.cpp` (modul `windowEx.dll`; `Plugins.link('windowEx.dll')` memicunya — nama modul di-lowercase di sisi daftar dan pencarian, jadi `windowEx` ≡ `windowex`).
Cek sintaks terhadap header fork: lolos (`g++ -std=c++14 -fsyntax-only`, juga tanpa `-fpermissive -w`: 0 peringatan dari berkas ini). **Belum dibangun NDK / belum dijalankan.**

## Kenapa bukan port wamsoft/windowEx
Upstream (di `src.zip`, `windowEx/main.cpp`) adalah Win32 murni (HWND, MenuItem, IME, WM_* hook). Biner APK 1.3.9 memuat pengganti bawaannya sendiri
(lihat [`motion_apk_vs_source.md`](motion_apk_vs_source.md)), yang sumbernya tidak ada. Shim ini **meniru kontrak yang dipakai skrip**, bukan perilaku Windows.

## Kebijakan per member
| Member | Perilaku di shim | Dasar |
|---|---|---|
| `Window.getNotificationNum(nama\|angka)` (statis) | tabel ±80 nomor pesan Windows tanpa `WM_` (mis. `SYSKEYDOWN`=0x104, `KEYDOWN`=0x100); tak dikenal → `-1`; angka dikembalikan apa adanya | manual windowEx; `keybinder.tjs` ip 220 |
| `Window.getNotificationName(angka)` (statis) | kebalikan; tak dikenal → void | manual |
| `registerExEvent()`, `setWindowIcon`, `resetWindowIcon`, `focusMenuByKey`, `showRestore` | no-op (void) | tidak ada WM_ di Android |
| `setMessageHook(on, ev)` | no-op, mengembalikan 1 | callback `onWindowsMessageHook` tidak pernah datang |
| `getClientRect()` / `getWindowRect()` / `getNormalRect()` | `%[x,y,w,h]` dari `innerWidth/innerHeight` (klien) dan `left/top/width/height` (jendela); void bila properti tak terbaca | manual: void = gagal |
| `getDisplayMonitors()` / `getMonitorInfo()` | satu monitor primer = area jendela (`monitor`,`work`,`intersect`,`primary`) | |
| `getCursorPos()` | void | tidak ada kursor global |
| `ncHitTest(x,y)` | 1 (HTCLIENT) | |
| properti `maximized`, `disableResize`, `exSystemMenu` | getter 0, setter diabaikan | |
| `MenuItem.rightJustify` | getter 0, setter diabaikan | |
| konstanta `nchtClient=1, nchtCaption=2, nchtSysMenu=3, nchtMenu=5, nchtMinButton=8, nchtMaxButton=9` | nilai Win32 | |

## Belum / ASUMSI
- ASUMSI: nilai kembalian di atas cukup untuk jalur Android (skrip memakai ini di `mainwindow.tjs`/`override.tjs` untuk mode jendela desktop; belum ditelusuri satu per satu).
- Tidak ada: `setCursorPos`, `enableNCMouseEvent`, `setDpiAwareness`, `setIconicPreview`, `onXxx` callback, dan sisanya dari 173 nama upstream — **tidak dipakai skrip yang diperiksa** (`mainwindow`, `override`, `keybinder`, `afterinit`, `system`, `initialize`, `motion`, 2 sumber d3d).
- `Window` instance yang dibuat **sebelum** `Plugins.link('windowEx.dll')` tidak mendapat method instance (member kelas disalin saat `new`); game me-link di awal `mainwindow.tjs` sebelum membuat jendela.
- Uji: `tests/tjs/t_motion_s19.tjs` bagian 1 (jalan di perangkat).
