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
  // hash: tiap perubahan 1 bit mengubah hasil; padding pitch diabaikan; bentuk berbeda = hasil berbeda
  { std::vector<uint8_t> px(20*256); for(size_t i=0;i<px.size();i++) px[i]=(uint8_t)(i*13);
    uint64_t h0=hashPixels(px.data(),256,37,20);
    for(int y=0;y<20;y++) for(int x=0;x<37*4;x++) for(int bit=0;bit<8;bit++){ px[y*256+x]^=1<<bit; assert(hashPixels(px.data(),256,37,20)!=h0); px[y*256+x]^=1<<bit; }
    px[37*4]^=0xFF; assert(hashPixels(px.data(),256,37,20)==h0);
    std::vector<uint8_t> z(4096,0); assert(hashPixels(z.data(),64,16,4)!=hashPixels(z.data(),32,8,8)); }
  puts("LULUS"); return 0;
}
