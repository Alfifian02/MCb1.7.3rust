#!/usr/bin/env python3
# xp3pull.py -- ambil HANYA berkas kecil yang berguna untuk analisis (skrip/layout/teks) dari XP3, kemas jadi satu zip.
# Pakai (Termux/PC):  python3 script/xp3pull.py <folder_game_atau_berkas.xp3> keluaran.zip [--ext tjs,ks,...] [--max-kb 2048]
# Tidak mengubah apa pun, tidak mengambil gambar/audio/video. Arsip yang gagal dibaca dilewati dengan pesan.
# Catatan: XP3 yang DIENKRIPSI per-berkas (filter cx dsb.) tidak didekripsi di sini; hasilnya akan terlihat acak,
# lihat kolom "mirip teks?" pada ringkasan. Berkas game ini sudah terbukti terbaca oleh fork lewat xp3filter.cpp.
import os, sys, struct, zlib, zipfile

DEFAULT_EXT = "tjs,ks,tsv,csv,toml,yaml,yml,json,txt,ini,xml,pbd,asd,func"

def read_index(f):
    f.seek(0); hdr = f.read(11)
    if hdr[:3] != b'XP3': raise ValueError("bukan XP3")
    off = struct.unpack('<Q', f.read(8))[0]
    f.seek(off); flag = f.read(1)[0]
    if flag == 0x80:                      # XP3 v2: header tambahan menunjuk ke indeks sebenarnya
        f.read(8); f.read(4); off2 = struct.unpack('<Q', f.read(8))[0]
        f.seek(off2); flag = f.read(1)[0]
    if flag & 7 == 0:
        return f.read(struct.unpack('<Q', f.read(8))[0])
    csz = struct.unpack('<Q', f.read(8))[0]; f.read(8)
    return zlib.decompress(f.read(csz))

def parse(raw):
    p = 0; out = []
    while p + 12 <= len(raw):
        tag = raw[p:p+4]; sz = struct.unpack('<Q', raw[p+4:p+12])[0]; body = raw[p+12:p+12+sz]; p += 12 + sz
        if tag != b'File': continue
        e = {'segs': []}; q = 0
        while q + 12 <= len(body):
            t = body[q:q+4]; s = struct.unpack('<Q', body[q+4:q+12])[0]; b = body[q+12:q+12+s]; q += 12 + s
            if t == b'info':
                flags, osz, psz, nl = struct.unpack('<IQQH', b[:22])
                e['osz'] = osz; e['name'] = b[22:22+nl*2].decode('utf-16le', 'replace')
            elif t == b'segm':
                for i in range(0, len(b), 28):
                    fl, o, os_, ps = struct.unpack('<IQQQ', b[i:i+28]); e['segs'].append((fl, o, ps))
        if 'name' in e: out.append(e)
    return out

def extract(f, e):
    buf = bytearray()
    for fl, off, psz in e['segs']:
        f.seek(off); d = f.read(psz)
        buf += zlib.decompress(d) if fl & 7 else d
    return bytes(buf)

def looks_texty(name, data):
    if name.lower().endswith(('.pbd',)): return data[:4] in (b'PSB\x00', b'mdf\x00') or data[:3] == b'PSB'
    if data[:7] == b'KBAD100': return True
    if data[:2] in (b'\xff\xfe', b'\xfe\xff') or data[:3] == b'\xef\xbb\xbf' or data[:8] == b'TJS2100\x00': return True
    sample = data[:400]
    return sum(1 for c in sample if c in (9, 10, 13) or 32 <= c < 127 or c >= 128) > 0.9 * max(len(sample), 1)

def main():
    if len(sys.argv) < 3: print(__doc__); return 2
    src, outzip = sys.argv[1], sys.argv[2]
    exts = set(DEFAULT_EXT.split(',')); maxkb = 2048
    a = sys.argv[3:]
    while a:
        k = a.pop(0)
        if k == '--ext': exts = set(a.pop(0).lower().split(','))
        elif k == '--max-kb': maxkb = int(a.pop(0))
    files = [src] if os.path.isfile(src) else sorted(os.path.join(src, n) for n in os.listdir(src) if n.lower().endswith('.xp3'))
    n_all = n_ok = n_bad = 0; total = 0
    with zipfile.ZipFile(outzip, 'w', zipfile.ZIP_DEFLATED) as z:
        for path in files:
            try:
                with open(path, 'rb') as f:
                    ents = parse(read_index(f))
                    got = 0
                    for e in ents:
                        n_all += 1
                        ext = e['name'].rsplit('.', 1)[-1].lower() if '.' in e['name'] else ''
                        if ext not in exts or e['osz'] > maxkb * 1024: continue
                        data = extract(f, e)
                        ok = looks_texty(e['name'], data); n_ok += ok; n_bad += (not ok)
                        z.writestr(os.path.basename(path) + '/' + e['name'], data); got += 1; total += len(data)
                    print("%-28s %6d berkas di arsip, %4d diambil" % (os.path.basename(path), len(ents), got))
            except Exception as ex:
                print("%-28s DILEWATI: %s" % (os.path.basename(path), ex))
        z.writestr('RINGKASAN.txt', "arsip=%d berkas_terlihat=%d diambil_mirip_teks=%d diambil_tidak_mirip=%d byte=%d\n" % (len(files), n_all, n_ok, n_bad, total))
    print("selesai: %s (%.1f MB) | mirip teks=%d, tidak mirip=%d" % (outzip, os.path.getsize(outzip) / 1048576.0, n_ok, n_bad))
    if n_bad > n_ok: print("PERINGATAN: kebanyakan isi tidak mirip teks -> kemungkinan XP3 terenkripsi per-berkas.")
    return 0

if __name__ == '__main__': sys.exit(main())
