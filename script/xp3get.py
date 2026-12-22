#!/usr/bin/env python3
# xp3get.py -- ambil SATU atau beberapa berkas dari sebuah XP3 (mis. yuzu_default.tjs dari patch.xp3).
# Pakai:  python3 script/xp3get.py patch.xp3 yuzu_default.tjs [lagi.tjs ...] [-o FOLDER_KELUARAN]
#         python3 script/xp3get.py patch.xp3 --list          (daftar isi)
#         python3 script/xp3get.py FOLDER_GAME "yuzulogo.mtn" "m2logo.mtn" "*.scn" -o keluaran    (FOLDER = cari di SEMUA .xp3 di dalamnya)
# Nama boleh memakai karakter pengganti * dan ? (mis. "title*.pimg"). Berkas > 64 MB dilewati kecuali --big.
# Nama dicocokkan tanpa memperhatikan huruf besar/kecil dan tanpa folder ("main\yuzu_default.tjs" cocok dengan "yuzu_default.tjs").
# Bila nama yang sama ada lebih dari satu kali, semuanya diambil dan diberi akhiran _1, _2, ...
import fnmatch, os, re, struct, sys, zlib

def read_index(f):
    f.seek(0)
    if f.read(3) != b'XP3': raise ValueError("bukan XP3")
    f.seek(11); off = struct.unpack('<Q', f.read(8))[0]
    f.seek(off); flag = f.read(1)[0]
    if flag == 0x80:
        f.read(8); f.read(4); off2 = struct.unpack('<Q', f.read(8))[0]
        f.seek(off2); flag = f.read(1)[0]
    if flag & 7 == 0: return f.read(struct.unpack('<Q', f.read(8))[0])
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
                _, osz, _, nl = struct.unpack('<IQQH', b[:22]); e['osz'] = osz; e['name'] = b[22:22+nl*2].decode('utf-16le', 'replace')
            elif t == b'segm':
                for i in range(0, len(b), 28):
                    fl, o, _, ps = struct.unpack('<IQQQ', b[i:i+28]); e['segs'].append((fl, o, ps))
        if 'name' in e: out.append(e)
    return out

def extract(f, e):
    buf = bytearray()
    for fl, off, psz in e['segs']:
        f.seek(off); d = f.read(psz); buf += zlib.decompress(d) if fl & 7 else d
    return bytes(buf)

def base(n): return re.split(r'[\\/>]', n)[-1].lower()

def main(a):
    if len(a) < 2: print(__doc__); return 2
    path = a[0]; out = '.'; names = []; lst = False; big = False; i = 1
    while i < len(a):
        if a[i] == '-o': out = a[i+1]; i += 2
        elif a[i] == '--list': lst = True; i += 1
        elif a[i] == '--big': big = True; i += 1
        else: names.append(a[i]); i += 1
    archives = [path]
    if os.path.isdir(path):
        archives = sorted(os.path.join(path, n) for n in os.listdir(path) if n.lower().endswith('.xp3'))
        if not archives: print("tidak ada .xp3 di folder itu"); return 1
    os.makedirs(out, exist_ok=True) if not lst else None
    found = {w: 0 for w in names}; rc = 0
    for arc in archives:
        try:
            with open(arc, 'rb') as f:
                ents = parse(read_index(f))
                if lst:
                    print("==", os.path.basename(arc))
                    for e in ents: print(e['osz'], e['name'])
                    print(len(ents), 'berkas'); continue
                for want in names:
                    pat = base(want)
                    hit = [e for e in ents if fnmatch.fnmatchcase(base(e['name']), pat)]
                    for k, e in enumerate(hit):
                        if e['osz'] > 64 * 1048576 and not big:
                            print("DILEWATI (>64 MB, pakai --big):", os.path.basename(arc), e['name'], e['osz']); continue
                        stem, ext = os.path.splitext(base(e['name']))
                        fn = os.path.basename(e['name']) if len(archives) == 1 and len(hit) == 1 else "%s__%s%s" % (stem, os.path.splitext(os.path.basename(arc))[0], ext if len(hit) == 1 else "_%d%s" % (k + 1, ext))
                        dst = os.path.join(out, fn); open(dst, 'wb').write(extract(f, e)); found[want] += 1
                        print("ok:", os.path.basename(arc), e['name'], "->", dst, e['osz'], "byte")
        except Exception as ex:
            print("DILEWATI arsip %s: %s" % (os.path.basename(arc), ex))
    for w, c in found.items():
        if not lst and c == 0: print("TIDAK ADA:", w); rc = 1
    return rc

if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
