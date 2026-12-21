// Uji tag [emb]: KAGEmbed::Build (S20) vs kode inline lama KAGParser.cpp (salinan verbatim di bawah sebagai refBuild).
// Dibangun oleh tests/tjs_host/kag_emb_test.sh (memakai objek mesin TJS2 dari work/obj).
#include "tjsCommHead.h"
#include "tjs.h"
#include "tjsError.h"
#include "tjsMessage.h"
#include "KAGEmbed.h"
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
using namespace TJS;
namespace TJS { void TJSReleaseRegex(){}  void TVPConsoleLog(const tjs_char*m){ } }
ttstr TVPGetMessageByLocale(const std::string &k){ return ttstr(); }
unsigned int TVPGetRoughTickCount32(){ return 0; }

// ---- salinan verbatim blok S19 (variabel `p`, `r_count`, ... ada di dalam) ----
static ttstr refBuild(const tjs_char *CurLineStr, tjs_int tagstartpos, tjs_int CurPos, const ttstr &exp, bool appendBackslash)
{
							// count '['
							const tjs_char *p = exp.c_str();
							tjs_int r_count = 0;
							while(*p)
							{
								if(*p == TJS_W('[')) r_count++;
								p++;
								r_count++;
							}

							tjs_int curposlen = TJS_strlen(CurLineStr + CurPos);
							tjs_int finallen = r_count + tagstartpos + curposlen;

							if(appendBackslash) finallen++;

							ttstr newbuf;

							tjs_char *d = newbuf.AllocBuffer(finallen + 1);

							TJS_strncpy_s(d, finallen + 1, CurLineStr, tagstartpos);
							d += tagstartpos;

							// escape '['
							p = exp.c_str();
							while(*p)
							{
								if(*p == TJS_W('['))
								{
									*d = TJS_W('['); d++;
									*d = TJS_W('['); d++;
								}
								else
								{
									*d = *p; d++;
								}
								p++;
							}

							TJS_strcpy(d, CurLineStr + CurPos);

							if(appendBackslash)
							{
								d += curposlen;
								*d = TJS_W('\\'); d++;
								*d = 0;
							}

							newbuf.FixLen();
							
	return newbuf;
}

static std::mt19937 rng(777);
static int rndi(int a,int b){ return std::uniform_int_distribution<int>(a,b)(rng); }
static ttstr rndstr(int n){ static const char al[]="ab[]\\ =\"'.,;xyz[[ "; std::string s; for(int i=0;i<n;i++) s+=al[rndi(0,sizeof(al)-2)]; return ttstr(s.c_str()); }
static bool same(const ttstr&a,const ttstr&b){ return TJS_strcmp(a.c_str(),b.c_str())==0; }
int main(){
	int fails=0, cases=0;
	for(int it=0; it<3000; it++){
		ttstr line = rndstr(rndi(0,40)); ttstr exp = rndstr(rndi(0,30));
		tjs_int len=(tjs_int)TJS_strlen(line.c_str()); tjs_int tag=rndi(0,len); tjs_int cur=rndi(tag,len);
		for(int bs=0; bs<2; bs++){
			ttstr a = refBuild(line.c_str(), tag, cur, exp, bs==1);
			ttstr b = KAGEmbed::Build(line.c_str(), tag, cur, exp, true, bs==1);
			cases++; if(!same(a,b)){ fails++; if(fails<5) printf("BEDA escape=true: iter=%d bs=%d\n",it,bs); }
			// escape=false: prefix + exp mentah + sisa baris (+ '\')
			ttstr c = KAGEmbed::Build(line.c_str(), tag, cur, exp, false, bs==1);
			std::basic_string<tjs_char> want(line.c_str(), line.c_str()+tag); want += exp.c_str(); want += (line.c_str()+cur); if(bs==1) want += TJS_W('\\');
			cases++; if(TJS_strcmp(c.c_str(), want.c_str())!=0){ fails++; if(fails<5) printf("BEDA escape=false: iter=%d bs=%d\n",it,bs); }
		}
	}
	// kasus nyata: yang dikirim createCallConfigFile
	{ ttstr line = ttstr(TJS_W("[emb escape=false exp=\"x\"]")); ttstr exp(TJS_W("[call storage='custom.ks']"));
	  ttstr r = KAGEmbed::Build(line.c_str(), 0, (tjs_int)TJS_strlen(line.c_str()), exp, false, false);
	  cases++; if(TJS_strcmp(r.c_str(), TJS_W("[call storage='custom.ks']"))!=0){ fails++; printf("BEDA kasus nyata\n"); }
	  ttstr r2 = KAGEmbed::Build(line.c_str(), 0, (tjs_int)TJS_strlen(line.c_str()), exp, true, false);
	  cases++; if(TJS_strcmp(r2.c_str(), TJS_W("[[call storage='custom.ks']"))!=0){ fails++; printf("BEDA kasus nyata escape=true\n"); } }
	printf("kasus=%d beda=%d\n%s\n",cases,fails,fails?"GAGAL":"LULUS");
	return fails?1:0;
}
