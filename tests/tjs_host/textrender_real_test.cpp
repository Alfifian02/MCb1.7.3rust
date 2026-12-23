// Menjalankan bytecode ASLI game (textrender.tjs, langrender.tjs) di atas textrender_stub.cpp.
#include "tjsError.h"
#include "tjsMessage.h"
#include "tjsObject.h"
#include "textrender_stub.cpp"
#include <cstdio>
#include <fstream>
#include <sstream>
namespace TJS { void TJSReleaseRegex(){}  void TVPConsoleLog(const tjs_char*){ } }
ttstr TVPGetMessageByLocale(const std::string &){ return ttstr(); }
unsigned int TVPGetRoughTickCount32(){ return 0; }
void TVPAddLog(const ttstr &) {}
static std::string to8(const tjs_char*m){ std::string s; for(;*m;++m){ unsigned c=*m; if(c<0x80) s+=(char)c; else if(c<0x800){ s+=(char)(0xC0|(c>>6)); s+=(char)(0x80|(c&63)); } else { s+=(char)(0xE0|(c>>12)); s+=(char)(0x80|((c>>6)&63)); s+=(char)(0x80|(c&63)); } } return s; }
static std::basic_string<tjs_char> from8(const std::string&u){ std::basic_string<tjs_char> w; size_t i=0; while(i<u.size()){ unsigned char c=u[i]; unsigned cp; int n; if(c<0x80){cp=c;n=1;} else if((c>>5)==6){cp=c&31;n=2;} else if((c>>4)==14){cp=c&15;n=3;} else {cp=c&7;n=4;} for(int k=1;k<n&&i+k<u.size();k++) cp=(cp<<6)|(u[i+k]&63); i+=n; if(cp>=0x10000){ cp-=0x10000; w.push_back(0xD800+(cp>>10)); w.push_back(0xDC00+(cp&1023)); } else w.push_back((tjs_char)cp);} return w; }

struct Con : iTJSConsoleOutput { void ExceptionPrint(const tjs_char *) override {} void Print(const tjs_char *m) override { printf("%s\n", to8(m).c_str()); } };
struct Out : tTJSDispatch { tjs_error TJS_INTF_METHOD FuncCall(tjs_uint32, const tjs_char *, tjs_uint32 *, tTJSVariant *, tjs_int n, tTJSVariant **p, iTJSDispatch2 *) override { if (n) printf("%s\n", to8(ttstr(*p[0]).c_str()).c_str()); return TJS_S_OK; } };
int main(int argc, char **argv) {
	tTJS *E = new tTJS(); Con con; E->SetConsoleOutput(&con); iTJSDispatch2 *g = E->GetGlobalNoAddRef();
	auto put = [&](const tjs_char *n, iTJSDispatch2 *d) { tTJSVariant v(d, (iTJSDispatch2 *)NULL); g->PropSet(TJS_MEMBERENSURE, n, NULL, &v, g); };
	put(TJS_W("TextRenderBase"), shim_TextRenderBase()); put(TJS_W("out"), new Out());
	try {
		E->ExecScript(TJS_W("var Plugins = %[link: function(n){}];"), NULL, NULL, NULL);
		for (int i = 1; i < argc; i++) {
			std::ifstream f(argv[i], std::ios::binary); std::stringstream ss; ss << f.rdbuf(); std::string b = ss.str();
			if (b.compare(0, 4, "TJS2") == 0) E->LoadByteCode((const tjs_uint8 *)b.data(), b.size());
			else { auto w = from8(b); E->ExecScript(w.c_str(), NULL, NULL, NULL); }
		}
	} catch (eTJSScriptError &x) { printf("GAGAL: %s (baris %d)\n", to8(x.GetMessage().c_str()).c_str(), (int)x.GetSourceLine()); return 1; }
	catch (eTJS &x) { printf("GAGAL: %s\n", to8(x.GetMessage().c_str()).c_str()); return 1; }
	return 0;
}
