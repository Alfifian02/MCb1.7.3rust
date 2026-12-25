#include "tjsCommHead.h"
#include "tjs.h"
#include "tjsError.h"
#include "motion/PsbToTjs.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <chrono>
#include <functional>
using namespace TJS;
namespace TJS { void TJSReleaseRegex(){} void TVPConsoleLog(const tjs_char*){} }
ttstr TVPGetMessageByLocale(const std::string &){ return ttstr(); }
unsigned int TVPGetRoughTickCount32(){ return 0; }
static double now(){ return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static ttstr run(tTJS*E,const char*src){ tTJSVariant r; try{ E->ExecScript(ttstr(src),&r);}catch(eTJS &e){ printf("EXC %s\n",e.GetMessage().AsNarrowStdString().c_str()); return ttstr("EXC"); } return ttstr(r); }
int main(int argc,char**argv){
  tTJS*E=new tTJS(); iTJSDispatch2*g=E->GetGlobalNoAddRef(); int fail=0;
  for(int a=1;a<argc;a++){
    std::ifstream in(argv[a],std::ios::binary); std::stringstream ss; ss<<in.rdbuf(); std::string b=ss.str();
    std::shared_ptr<psb::File> f(new psb::File()); double t0=now();
    if(!f->load((const uint8_t*)b.data(),b.size())){ printf("gagal %s %s\n",argv[a],f->error()); continue; }
    double t1=now(); double tE,tEd,tL,tLd;
    { tTJSVariant v=psbtjs::convert(*f,f->root); tE=now()-t1; double t=now(); v.Clear(); tEd=now()-t; }
    { double t=now(); tTJSVariant v=psbtjs::convertLazy(f); tL=now()-t; t=now(); v.Clear(); tLd=now()-t; }
    printf("%s: parse %.3f | lama konversi %.3f buang %.3f | baru konversi %.4f buang %.4f\n",argv[a],t1-t0,tE,tEd,tL,tLd);
    tTJSVariant ev=psbtjs::convert(*f,f->root), lz=psbtjs::convertLazy(f);
    { std::shared_ptr<psb::File> x(new psb::File()); x->load((const uint8_t*)b.data(),b.size()); double t=now(); x.reset(); printf("  buang pohon mentah PSB %.3f\n",now()-t); }
    f.reset();   // File harus tetap hidup lewat anggota malas
    g->PropSet(TJS_MEMBERENSURE,TJS_W("E"),0,&ev,g); g->PropSet(TJS_MEMBERENSURE,TJS_W("L"),0,&lz,g);
    const char*cmp=
      "var bad=0, n=0; function eq(a,b){ n++; if(typeof a!=typeof b) return bad++;"
      " if(a===void) return; if(typeof a=='Object'){ if(a===null){ if(b!==null) bad++; return; }"
      "  if(a instanceof 'Array'){ if(a.count!=b.count) return bad++; for(var i=0;i<a.count;i++) eq(a[i],b[i]); return; }"
      "  if(a instanceof 'Dictionary'){ var k=[]; k.assign(a); var m=[]; m.assign(b); if(k.count!=m.count) return bad++;"
      "   for(var i=0;i<k.count;i+=2) eq(a[k[i]], b[k[i]]); return; } return; }"   // Octet dll dilewati
      " if(a!=b) bad++; }"
      // semantik: identitas, penulisan, salinan assign, typeof
      "var s=L.scenes[0]; if(s!==void){ if(typeof s.texts!='undefined' && typeof s.texts=='Object'){ if(!(s.texts===s['texts'])) bad++; }"
      " var c=%[]; (Dictionary.assign incontextof c)(L.scenes[L.scenes.count-1], false); var o=L.scenes[L.scenes.count-1]; if(c.lines!==void && !(c.lines===o.lines)) bad+=1000; }"
      "eq(E,L); eq(E,L); return 'simpul='+n+' beda='+bad;";
    ttstr r=run(E,cmp); printf("  %s\n",r.AsNarrowStdString().c_str()); if(r.IndexOf(TJS_W("beda=0"))<0) fail=1;
    tTJSVariant w=psbtjs::convertLazy(std::shared_ptr<psb::File>([&]{ std::shared_ptr<psb::File> x(new psb::File()); x->load((const uint8_t*)b.data(),b.size()); return x;}()));
    g->PropSet(TJS_MEMBERENSURE,TJS_W("W"),0,&w,g);
    // flowchart: hanya satu baris + jumlah teks
    { double t=now(); ttstr r3=run(E,"var sc=W.scenes[0]; var n=sc.lines!==void?sc.lines.count:0; var m=sc.texts!==void?sc.texts.count:0;"
        " var ok=1; if(n){ var a=sc.lines[n>>1]; ok=(a===sc.lines[n>>1]); var c=[]; c.assign(sc.lines); var z=c[0]; var y=sc.lines[0]; if(typeof z!=typeof y) ok=0; }"
        " return 'baris='+n+' teks='+m+' identitas='+ok;");
      printf("  %s (%.4f dtk)\n",r3.AsNarrowStdString().c_str(),now()-t); if(r3.IndexOf(TJS_W("identitas=1"))<0) fail=1; }
    { tTJSVariant w2=psbtjs::convertLazy(std::shared_ptr<psb::File>([&]{ std::shared_ptr<psb::File> x(new psb::File()); x->load((const uint8_t*)b.data(),b.size()); return x;}()));
      g->PropSet(TJS_MEMBERENSURE,TJS_W("M"),0,&w2,g);
      ttstr r4=run(E,"var bad=0,n=0; for(var i=0;i<M.scenes.count;i++){ var L=M.scenes[i].lines; if(L===void) continue; for(var j=0;j<L.count;j++){ var raw=&L[j]; if(raw instanceof 'Array'){ var c=raw.count; var f=c?raw[0]:void; var d=[]; d.assign(raw); if(d.count!=c || L[j].count!=c) bad++; n++; } } } return 'mentah='+n+' beda='+bad;");
      printf("  %s\n",r4.AsNarrowStdString().c_str()); if(r4.IndexOf(TJS_W("beda=0"))<0) fail=1; g->DeleteMember(0,TJS_W("M"),0,g); }
    ttstr r2=run(E,"var s=W.scenes[0]; s.lines=5; var x=s.lines; invalidate W.scenes; return x==5?'tulis OK':'tulis SALAH';");
    printf("  %s\n",r2.AsNarrowStdString().c_str());
    E->ExecScript(ttstr("global.E=void; global.L=void; global.W=void;"));
  }
  return fail;
}
