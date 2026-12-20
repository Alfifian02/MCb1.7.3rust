#!/usr/bin/env python3
"""Identifier TJS (string UTF-16LE) di libgame.so APK yang TIDAK muncul di source build (S19).
Pakai: apk_only_idents.py LIBGAME.so SOURCEBUILD_DIR FORK_SRC_DIR OUT.tsv
Keluaran TSV: offset <TAB> identifier <TAB> 'fork' bila fork sudah memilikinya (mis. stub buatan kita).
Catatan: ini string, bukan simbol (libgame.so di-strip). Klaster alamat berdekatan = satu modul (mis. 0x14d512a = Motion)."""
import re, os, sys
lib, sb_dir, fk_dir, out = sys.argv[1:5]
data = open(lib, "rb").read()
items = [(m.start(), m.group().decode('utf-16le')) for m in re.finditer(rb'(?:[\x20-\x7e]\x00){4,}', data)]
ident = re.compile(r'^[A-Za-z_][A-Za-z0-9_]{3,}$')
cand = {}
for off, s in items:
    if ident.match(s): cand.setdefault(s, off)
def corpus(root):
    toks = set()
    for dp, dn, fn in os.walk(root):
        for f in fn:
            if f.endswith(('.cpp', '.h', '.hpp', '.c', '.cc', '.mm', '.tjs', '.mk', '.txt', '.java', '.inl', '.y', '.l')):
                try: t = open(os.path.join(dp, f), encoding='utf-8', errors='ignore').read()
                except OSError: continue
                toks.update(re.findall(r'[A-Za-z_][A-Za-z0-9_]{3,}', t))
    return toks
sb, fk = corpus(sb_dir), corpus(fk_dir)
only = {s: o for s, o in cand.items() if s not in sb}
print("identifier UTF-16 di APK:", len(cand), "| tidak ada di source build:", len(only), "| di antaranya sudah ada di fork:", sum(1 for s in only if s in fk))
with open(out, "w") as f:
    for s, o in sorted(only.items(), key=lambda x: x[1]): f.write("%#010x\t%s\t%s\n" % (o, s, 'fork' if s in fk else ''))
