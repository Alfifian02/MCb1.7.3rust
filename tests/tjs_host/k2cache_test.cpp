#include "k2cache.h"
#include <cassert>
#include <cstdio>
int main(){
  using namespace k2cache; Cache c(1000*4*8);   // muat 8 gambar 100x10
  std::vector<uint8_t> a(10*512), b(10*512,0xEE);
  for(size_t i=0;i<a.size();i++) a[i]=(uint8_t)(i*7);
  Key k{1,50,50,100,10,2}; assert(!c.get(k,b.data(),512)); c.put(k,a.data(),512); assert(c.get(k,b.data(),512));
  for(int y=0;y<10;y++){ assert(!memcmp(&a[y*512],&b[y*512],400)); assert(b[y*512+400]==0xEE); }   // pitch dihormati
  Key k2=k; k2.hash=2; assert(!c.get(k2,b.data(),512)); Key k3=k; k3.param=3; assert(!c.get(k3,b.data(),512));
  for(int i=10;i<40;i++){ Key n=k; n.hash=i; c.put(n,a.data(),512); assert(c.get(k,b.data(),512)); assert(c.bytes()<=1000*4*8); }  // yang sering dipakai bertahan
  Key old=k; old.hash=10; assert(!c.get(old,b.data(),512));
  Key big=k; big.dw=1000; big.dh=100; std::vector<uint8_t> h(400000); c.put(big,h.data(),4000); assert(!c.get(big,h.data(),4000));
  puts("LULUS"); return 0;
}
