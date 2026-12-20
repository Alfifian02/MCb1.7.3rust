import sys, numpy as np
from PIL import Image
raw = np.fromfile(sys.argv[1], dtype=np.uint8); N = raw.size // 12
src, dst, out = raw[:N*4].reshape(N,4), raw[N*4:N*8].reshape(N,4), raw[N*8:].reshape(N,4)   # BGRA
def img(a): return Image.fromarray(np.ascontiguousarray(a[:, [2,1,0,3]]).reshape(1, N, 4), 'RGBA')
ref = np.array(Image.alpha_composite(img(dst), img(src))).reshape(N,4)[:, [2,1,0,3]].astype(int)
d = np.abs(ref - out.astype(int))
# warna piksel dengan alfa hasil 0 tidak bermakna
m = ref[:,3] > 0
print("selisih maks warna %d (rata2 %.4f) | alfa maks %d | piksel selisih>1: %d dari %d" % (d[m][:, :3].max(), d[m][:, :3].mean(), d[:,3].max(), int((d[m][:, :3] > 1).any(axis=1).sum()), N))
sys.exit(0 if d[m][:, :3].max() <= 1 and d[:,3].max() <= 1 else 1)
