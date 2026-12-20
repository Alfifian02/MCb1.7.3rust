#!/usr/bin/env python3
"""Bandingkan keluaran motion_test (C++) dengan renderer referensi Python (mtnref.py). Pakai: motion_compare.py BERKAS.mtn OBJEK LABEL OUTDIR t1 t2 ..."""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'psbref'))
from mtnref import Motion, render
import numpy as np
mtn, obj, lab, outdir = sys.argv[1:5]; times = [float(x) for x in sys.argv[5:]]
mo = Motion(mtn); m = mo.r['object'][obj]['motion'][lab]; bad = 0
for t in times:
    ref = np.asarray(render(mo, m, t).convert('RGB'), dtype=int)
    cpp = np.fromfile(os.path.join(outdir, 't_%g.raw' % t), dtype=np.uint8).reshape(ref.shape).astype(int)
    d = np.abs(ref - cpp)
    mean, p99, big = d.mean(), np.percentile(d, 99.9), (d.max(axis=2) > 8).mean() * 100
    ok = mean < 0.5 and big < 0.5
    bad += (not ok)
    print('t=%-6g selisih rata-rata %.3f | persentil 99.9 = %d | piksel selisih>8: %.3f%%  %s' % (t, mean, p99, big, 'OK' if ok else 'GAGAL'))
sys.exit(1 if bad else 0)
