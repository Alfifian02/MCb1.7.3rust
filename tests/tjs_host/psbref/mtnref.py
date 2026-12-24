"""Renderer referensi .mtn (subset): pohon layer, tween berkurva Bezier, coord/zoom/angle/opa. Hanya untuk validasi pemahaman format."""
import sys, math
sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
from psb import PSB, Res
from PIL import Image

def rl_decode(data, align=4):
    out = bytearray(); i = 0; n = len(data)
    while i < n:
        b = data[i]; i += 1
        if b & 0x80:
            ln = (b ^ 0x80) + 3; out += data[i:i+align] * ln; i += align
        else:
            ln = b + 1; out += data[i:i+ln*align]; i += ln*align
    return bytes(out)

def bez(curve, u):
    """kurva Bezier kubik: x(t)=u -> y(t). curve = {'x':[..4], 'y':[..4]}"""
    if not curve or 'x' not in curve: return u
    xs, ys = curve['x'], curve['y']
    def B(p, t): return (1-t)**3*p[0] + 3*(1-t)**2*t*p[1] + 3*(1-t)*t*t*p[2] + t**3*p[3]
    lo, hi = 0.0, 1.0
    for _ in range(40):
        mid = (lo + hi) / 2
        if B(xs, mid) < u: lo = mid
        else: hi = mid
    return B(ys, (lo + hi) / 2)

class Motion:
    def __init__(self, path):
        self.p = PSB(open(path, 'rb').read()); self.r = self.p.root()
        self.W = self.r['screenSize']['width']; self.H = self.r['screenSize']['height']
        self.icons = {}
        for sn, sv in self.r['source'].items():
            for n, ic in sv['icon'].items():
                self.icons['src/%s/%s' % (sn, n)] = ic
        self._img = {}
    def icon_image(self, key):
        if key not in self._img:
            ic = self.icons[key]
            raw = ic['pixel'].data(); rl = ic.get('compress') == 'RL'   # [k2-S20] palet 8-bit dan data tanpa kompresi
            if 'pal' in ic:
                pal = ic['pal'].data(); idx = rl_decode(raw, 1) if rl else raw
                raw = b''.join(pal[i*4:i*4+4] for i in idx[:ic['width']*ic['height']])
            elif rl: raw = rl_decode(raw)
            self._img[key] = Image.frombytes('RGBA', (ic['width'], ic['height']), bytes(raw), 'raw', 'BGRA')
        return self._img[key], self.icons[key]

DEF = dict(coord=[0, 0, 0], zx=1.0, zy=1.0, angle=0.0, opa=255, ox=0, oy=0)

def frame_state(layer, t):
    """-> dict properti pada waktu t, atau None bila layer tidak aktif."""
    fl = layer.get('frameList') or []
    idx = -1
    for i, fr in enumerate(fl):
        if fr['time'] <= t: idx = i
    if idx < 0: return None
    fr = fl[idx]; c = fr.get('content')
    if not isinstance(c, dict): return None           # frame kosong = layer tidak aktif
    st = dict(DEF); st.update({k: v for k, v in c.items()})
    st['src'] = c.get('src')
    if fr['type'] == 3 and idx + 1 < len(fl):          # tween ke frame berikutnya
        nx = fl[idx + 1]; nc = nx.get('content')
        if isinstance(nc, dict):
            u = (t - fr['time']) / float(nx['time'] - fr['time'])
            def lerp(a, b, e): return a + (b - a) * e
            ec = bez(c.get('ccc'), u); ez = bez(c.get('zcc'), u); ea = bez(c.get('acc'), u)
            c0 = c.get('coord', DEF['coord']); c1 = nc.get('coord', DEF['coord'])
            st['coord'] = [lerp(c0[i], c1[i], ec) for i in range(3)]
            for k in ('zx', 'zy'): st[k] = lerp(c.get(k, 1.0), nc.get(k, 1.0), ez)
            st['angle'] = lerp(c.get('angle', 0.0), nc.get('angle', 0.0), ea)
            st['opa'] = lerp(c.get('opa', 255), nc.get('opa', 255), ea)
    return st

def mat_mul(a, b):   # afin 2x3 [[a,b,tx],[c,d,ty]]
    return [[a[0][0]*b[0][0]+a[0][1]*b[1][0], a[0][0]*b[0][1]+a[0][1]*b[1][1], a[0][0]*b[0][2]+a[0][1]*b[1][2]+a[0][2]],
            [a[1][0]*b[0][0]+a[1][1]*b[1][0], a[1][0]*b[0][1]+a[1][1]*b[1][1], a[1][0]*b[0][2]+a[1][1]*b[1][2]+a[1][2]]]

def local_mat(st):
    a = math.radians(st['angle']); ca, sa = math.cos(a), math.sin(a)
    return [[ca*st['zx'], -sa*st['zy'], st['coord'][0]], [sa*st['zx'], ca*st['zy'], st['coord'][1]]]

def render(mo, motion, t, canvas=None, skip_types=(12,)):
    W, H = mo.W, mo.H
    canvas = canvas or Image.new('RGBA', (W, H), (0, 0, 0, 255))
    base = [[1, 0, W/2.0], [0, 1, H/2.0]]
    def draw(layer, parent, opa_parent):
        # [k2-S29] 'visible' diabaikan (tanda editor), sama seperti MotionCore.h
        st = frame_state(layer, t)
        if st is None: return
        M = mat_mul(parent, local_mat(st)); opa = opa_parent * (st['opa'] / 255.0)
        src = st.get('src')
        if layer.get('type') == 0 and layer.get('type') not in skip_types and src in mo.icons:
            im, ic = mo.icon_image(src)
            ox, oy = ic['originX'] + st.get('ox', 0) * 0, ic['originY'] + 0
            # piksel ikon p -> kanvas: M * (p - origin)
            T = mat_mul(M, [[1, 0, -(ic['originX'] + st.get('ox', 0))], [0, 1, -(ic['originY'] + st.get('oy', 0))]])  # [k2-S20] tanda ox/oy (lihat MotionCore.h)
            a, b, tx = T[0]; c, d, ty = T[1]
            det = a*d - b*c
            if abs(det) > 1e-9:
                inv = [d/det, -b/det, (b*ty - d*tx)/det, -c/det, a/det, (c*tx - a*ty)/det]
                layerimg = im.transform((W, H), Image.AFFINE, inv, resample=Image.BILINEAR)
                if opa < 0.999:
                    r, g, bb, al = layerimg.split(); al = al.point(lambda v: int(v * opa)); layerimg = Image.merge('RGBA', (r, g, bb, al))
                canvas.alpha_composite(layerimg)
        for ch in layer.get('children') or []:
            draw(ch, M, opa)
    for l in motion['layer']: draw(l, base, 1.0)
    return canvas

if __name__ == '__main__':
    mo = Motion(sys.argv[1] if len(sys.argv)>1 else 'title_bg.mtn')
    m = mo.r['object']['title_bg']['motion']['title']
    print('lastTime', m['lastTime'], 'loopTime', m['loopTime'])
    times = [float(x) for x in sys.argv[1:]] or [0, 40, 80, 120, 149, 160]
    ims = []
    for t in times:
        im = render(mo, m, t).convert('RGB'); im.thumbnail((640, 360)); ims.append((t, im))
    cols = 3; rows = (len(ims) + cols - 1) // cols
    sheet = Image.new('RGB', (640*cols, 360*rows), (40, 40, 40))
    for i, (t, im) in enumerate(ims): sheet.paste(im, ((i % cols)*640, (i//cols)*360))
    sheet.save('/home/claude/psb/title_frames.png'); print('times', times, sheet.size)
