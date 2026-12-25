# Banding K2Resize dengan cv2.INTER_AREA.  Jalankan: python3 tests/tjs_host/k2resize_test.py  (butuh g++, numpy, opencv)
import ctypes, os, subprocess, tempfile, time, numpy as np, cv2
here = os.path.dirname(os.path.abspath(__file__)); d = tempfile.mkdtemp()
open(d+'/w.cpp','w').write('''#include "K2Resize.h"
#include "K2Pool.h"
extern "C" int k2(const uint8_t*s,int sp,int sw,int sh,uint8_t*o,int dp,int dw,int dh,int th){
  static k2pool::Pool &p=*new k2pool::Pool(3);
  return k2resize::areaDown(s,sp,sw,sh,o,dp,dw,dh,th,[&](int n,const std::function<void(int)>&f){p.run(n,f);}); }''')
core = here+'/../../src/core'
subprocess.check_call(['g++','-std=c++14','-O2','-shared','-fPIC','-I'+core+'/visual','-I'+core+'/utils',d+'/w.cpp','-o',d+'/w.so','-lpthread'])
k2 = ctypes.CDLL(d+'/w.so').k2
def run(a, dw, dh, th=4):
    out = np.full((dh+1, dw+3, 4), 77, np.uint8)
    ok = k2(a.ctypes.data_as(ctypes.c_void_p), a.strides[0], a.shape[1], a.shape[0], out.ctypes.data_as(ctypes.c_void_p), out.strides[0], dw, dh, th)
    assert ok and (out[dh] == 77).all() and (out[:, dw:] == 77).all()   # tidak menulis di luar area
    return out[:dh, :dw]
rng = np.random.default_rng(1); worst = 0
sizes = [(1286,1666,565,734),(1351,1687,593,743),(1351,1689,593,743),(1584,1921,1188,1440),(1524,1922,1143,1440),
         (793,1573,333,661),(2358,1804,1769,1353),(1388,1922,1040,1440),(1280,720,640,360),(900,900,300,300),(50,40,50,40),(17,13,1,1),(5,3,4,2)]
sizes += [(w,h,int(rng.integers(1,w+1)),int(rng.integers(1,h+1))) for w,h in rng.integers(1,200,(400,2)).tolist()]
for sw,sh,dw,dh in sizes:
    for a in (rng.integers(0,256,(sh,sw,4),dtype=np.uint8), np.full((sh,sw,4),255,np.uint8)):
        ref = cv2.resize(a,(dw,dh),interpolation=cv2.INTER_AREA).reshape(dh,dw,4)
        o = run(a,dw,dh); diff = np.abs(o.astype(int)-ref.astype(int)).max(); worst = max(worst,int(diff))
        assert diff <= 1, (sw,sh,dw,dh,diff)
        assert (run(a,dw,dh,1) == o).all()
print('LULUS', len(sizes), 'ukuran, selisih maksimum terhadap OpenCV:', worst)
a = rng.integers(0,256,(1666,1286,4),dtype=np.uint8); cv2.setNumThreads(1)
for name,f in (('opencv 1 thread',lambda: cv2.resize(a,(565,734),interpolation=cv2.INTER_AREA)),('k2 1 thread',lambda: run(a,565,734,1))):
    t=time.perf_counter(); [f() for _ in range(40)]; print(name, round((time.perf_counter()-t)/40*1000,1),'ms')
