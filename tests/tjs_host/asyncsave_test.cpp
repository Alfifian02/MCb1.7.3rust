#include "AsyncSave.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
static std::string rd(const std::string &p){ std::ifstream f(p,std::ios::binary); std::stringstream s; s<<f.rdbuf(); return s.str(); }
int main(){
  mkdir("/tmp/as",0777); mkdir("/tmp/as/savedata",0777);
  std::string p="/tmp/as/savedata/a.ksd";
  assert(!k2async::write("/tmp/as/other.txt","x",1));          // di luar savedata: sinkron
  assert(!k2async::write("/tmp/tidakada/savedata/a","x",1));   // folder tak bisa ditulis: sinkron
  double worst=0;
  for(int i=0;i<200;i++){ std::string d(200000+i,'a'+i%26);
    auto t=std::chrono::steady_clock::now(); assert(k2async::write(p,d.data(),d.size()));
    double e=std::chrono::duration<double>(std::chrono::steady_clock::now()-t).count(); if(e>worst) worst=e;
    if(i%7==0){ k2async::wait(p.c_str()); assert(rd(p)==d); } }
  k2async::waitDir("/tmp/as/savedata/"); assert(rd(p)==std::string(200199,'a'+199%26));
  assert(k2async::write(p,"",0)); k2async::wait(); assert(rd(p).empty());
  assert(access((p+".k2tmp").c_str(),F_OK)!=0);
  printf("LULUS, antre terlama %.4f dtk\n",worst); return 0;
}
