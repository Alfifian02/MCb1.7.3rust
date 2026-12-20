#!/usr/bin/env python3
"""psbdump -- bongkar berkas PSB (.mtn .psb .pimg .pbd), tanpa enkripsi/MDF.
  psbdump.py dump    BERKAS [--depth N] [--items N]   tampilkan struktur
  psbdump.py extract BERKAS OUTDIR                    simpan semua resource; ikon 'RL' jadi PNG (butuh Pillow)
"""
import sys, os, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from psb import PSB, Res, dump

def rl_decode(data, align=4):
    out = bytearray(); i = 0; n = len(data)
    while i < n:
        b = data[i]; i += 1
        if b & 0x80:
            ln = (b ^ 0x80) + 3; out += data[i:i+align] * ln; i += align
        else:
            ln = b + 1; out += data[i:i+ln*align]; i += ln*align
    return bytes(out)

def walk(v, path=()):
    if isinstance(v, dict):
        for k, x in v.items(): yield from walk(x, path + (k,))
    elif isinstance(v, list):
        for i, x in enumerate(v): yield from walk(x, path + (str(i),))
    else:
        yield path, v

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('cmd', choices=['dump', 'extract']); ap.add_argument('file')
    ap.add_argument('out', nargs='?'); ap.add_argument('--depth', type=int, default=3); ap.add_argument('--items', type=int, default=12)
    a = ap.parse_args()
    p = PSB(open(a.file, 'rb').read()); root = p.root()
    if a.cmd == 'dump':
        print('PSB v%d  nama=%d  string=%d  resource=%d' % (p.ver, len(p.names), len(p.strings), len(p.choff)))
        print(dump(root, 0, a.depth, a.items)); return
    os.makedirs(a.out, exist_ok=True)
    try: from PIL import Image
    except Exception: Image = None
    n = 0
    def icons(v):
        if isinstance(v, dict):
            if 'compress' in v and 'width' in v and isinstance(v.get('pixel'), Res): yield v
            for x in v.values(): yield from icons(x)
        elif isinstance(v, list):
            for x in v: yield from icons(x)
    seen = set()
    for ic in icons(root):
        res = ic['pixel']; seen.add(id(res))
        if ic['compress'] == 'RL' and Image:
            im = Image.frombytes('RGBA', (ic['width'], ic['height']), rl_decode(res.data()), 'raw', 'BGRA')
            im.save(os.path.join(a.out, 'icon_%03d_%dx%d.png' % (n, ic['width'], ic['height']))); n += 1
    for path, v in walk(root):
        if isinstance(v, Res) and id(v) not in seen:
            name = '_'.join(path).replace('/', '_')[:80]
            open(os.path.join(a.out, 'res_%d_%s.bin' % (v.i, name)), 'wb').write(v.data())
    print('selesai:', n, 'ikon RL ->PNG;', 'resource lain disimpan sebagai .bin')
main()
