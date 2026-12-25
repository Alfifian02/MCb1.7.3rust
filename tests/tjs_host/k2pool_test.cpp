#include "K2Pool.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <set>
#include <stdexcept>
#include <vector>
int main(){
  k2pool::Pool &p = *new k2pool::Pool(3);   // seperti global(): tidak pernah dihancurkan
  for(int it=0;it<2000;it++){ int n=1+it%8; std::vector<int> hit(n,0); p.run(n,[&](int i){hit[i]++;}); for(int v:hit) assert(v==1); }
  std::atomic<int> c{0}; p.run(4,[&](int){ p.run(4,[&](int){c++;}); }); assert(c==16);      // bersarang
  std::thread o([&]{ for(int i=0;i<500;i++){ std::atomic<int> k{0}; p.run(5,[&](int){k++;}); assert(k==5);} });
  for(int i=0;i<500;i++){ std::atomic<int> k{0}; p.run(5,[&](int){k++;}); assert(k==5);} o.join();   // dua pemanggil
  bool got=false; try{ p.run(4,[](int i){ if(i==2) throw std::runtime_error("x"); }); }catch(std::runtime_error&){got=true;} assert(got);
  std::atomic<int> k{0}; p.run(4,[&](int){k++;}); assert(k==4);
  std::mutex m; std::set<std::thread::id> ids; p.run(4,[&](int){ { std::lock_guard<std::mutex> g(m); ids.insert(std::this_thread::get_id()); } std::this_thread::sleep_for(std::chrono::milliseconds(50)); });
  printf("LULUS, thread terpakai %zu\n",ids.size()); assert(ids.size()==4); return 0;
}
