#!/usr/bin/env python3
# xp3get.py -- ambil SATU atau beberapa berkas dari sebuah XP3 (mis. yuzu_default.tjs dari patch.xp3).
# Pakai:  python3 script/xp3get.py patch.xp3 yuzu_default.tjs [lagi.tjs ...] [-o FOLDER_KELUARAN]
#         python3 script/xp3get.py patch.xp3 --list          (daftar isi)
# Nama dicocokkan tanpa memperhatikan huruf besar/kecil dan tanpa folder ("main\yuzu_default.tjs" cocok dengan "yuzu_default.tjs").
# Bila nama yang sama ada lebih dari satu kali, semuanya diambil dan diberi akhiran _1, _2, ...
import os, re, struct, sys, zlib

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
    path = a[0]; out = '.'; names = []; lst = False; i = 1
    while i < len(a):
        if a[i] == '-o': out = a[i+1]; i += 2
        elif a[i] == '--list': lst = True; i += 1
        else: names.append(a[i]); i += 1
    with open(path, 'rb') as f:
        ents = parse(read_index(f))
        if lst:
            for e in ents: print(e['osz'], e['name'])
            print(len(ents), 'berkas'); return 0
        os.makedirs(out, exist_ok=True); miss = 0
        for want in names:
            hit = [e for e in ents if base(e['name']) == base(want)]
            if not hit: print("TIDAK ADA:", want); miss += 1; continue
            for k, e in enumerate(hit):
                fn = base(e['name']) if len(hit) == 1 else "%s_%d%s" % (os.path.splitext(base(e['name']))[0], k + 1, os.path.splitext(base(e['name']))[1])
                dst = os.path.join(out, fn); open(dst, 'wb').write(extract(f, e)); print("ok:", e['name'], "->", dst, e['osz'], "byte")
        return 1 if miss else 0

if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
