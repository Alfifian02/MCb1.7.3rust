#!/usr/bin/env python3
# xp3make.py -- bungkus berkas menjadi XP3 kecil (zlib, tanpa enkripsi) agar bisa dipasang sebagai patch tanpa membongkar patch.xp3.
# Pakai:  python3 script/xp3make.py keluaran.xp3 berkas1.tjs [berkas2 ...]     (nama di dalam arsip = nama berkas, tanpa folder)
# Urutan muat game ini (log 08:51): ... patch.xp3, patch2.xp3, [patch3.xp3, patch_append0..99.xp3 bila ada], lllpatch.xp3.
# Entri yang dimuat belakangan menang -> "patch_append0.xp3" menimpa patch.xp3/patch2.xp3 tetapi dikalahkan lllpatch.xp3.
import os, struct, sys, zlib

def build(out, paths):
    data = bytearray(); ent = bytearray()
    data += b'XP3\r\n \n\x1a\x8bg\x01' + b'\0' * 8          # header + penampung offset indeks
    for p in paths:
        raw = open(p, 'rb').read(); name = os.path.basename(p); nm = name.encode('utf-16le')
        comp = zlib.compress(raw, 9); off = len(data); data += comp
        info = struct.pack('<IQQH', 0, len(raw), len(comp), len(name)) + nm
        segm = struct.pack('<IQQQ', 1, off, len(raw), len(comp))
        adlr = struct.pack('<I', zlib.adler32(raw) & 0xffffffff)
        body = b'info' + struct.pack('<Q', len(info)) + info + b'segm' + struct.pack('<Q', len(segm)) + segm + b'adlr' + struct.pack('<Q', len(adlr)) + adlr
        ent += b'File' + struct.pack('<Q', len(body)) + body
    idx_off = len(data); ic = zlib.compress(bytes(ent), 9)
    data += b'\x01' + struct.pack('<QQ', len(ic), len(ent)) + ic
    data[11:19] = struct.pack('<Q', idx_off)
    open(out, 'wb').write(bytes(data)); return len(data)

if __name__ == '__main__':
    if len(sys.argv) < 3: print(__doc__); sys.exit(2)
    n = build(sys.argv[1], sys.argv[2:]); print("dibuat: %s (%d byte, %d berkas)" % (sys.argv[1], n, len(sys.argv) - 2))
