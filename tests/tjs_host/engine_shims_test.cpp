// Uji perbaikan engine pengganti tambalan patch game (k2-S20): global hasProperty() dan assign/assignStruct dengan sumber void.
#include "tjsCommHead.h"
#include "tjs.h"
#include "tjsError.h"
#include "tjsMessage.h"
#include "ScriptsHasProperty.h"
#include <cstdio>
#include <string>
using namespace TJS;
namespace TJS { void TJSReleaseRegex(){}  void TVPConsoleLog(const tjs_char*m){ } }
ttstr TVPGetMessageByLocale(const std::string &k){ return ttstr(); }
unsigned int TVPGetRoughTickCount32(){ return 0; }

static std::string narrow(const ttstr &s) { std::string r; const tjs_char *p = s.c_str(); while (*p) r += (char)*p++; return r; }

int main() {
	tTJS *engine = new tTJS();
	iTJSDispatch2 *global = engine->GetGlobalNoAddRef();
	TVPScriptsHasProperty::Register(global);
	const tjs_char *script = TJS_W(
		"var out = \"\";\n"
		"class A { var x = 1; var v; function f() { return 0; } function test() { return \"\" + hasProperty(\"x\") + hasProperty(\"v\") + hasProperty(\"f\") + hasProperty(\"zzz\"); } }\n"
		"out += \"kelas=\" + (new A()).test() + \" \";\n"
		"var d = %[ a : 1 ]; d.t = function() { return \"\" + hasProperty(\"a\") + hasProperty(\"b\"); } incontextof d; out += \"dict=\" + d.t() + \" \";\n"
		"var D = %[ k : 1 ]; (Dictionary.assignStruct incontextof D)(void); out += \"assignStruct=\" + (D.k === void) + \" \";\n"
		"var D2 = %[ k : 1 ]; (Dictionary.assign incontextof D2)(void); out += \"assign=\" + (D2.k === void) + \" \";\n"
		"var D3 = %[ k : 1 ]; (Dictionary.assign incontextof D3)(void, false); out += \"assignNoClear=\" + D3.k + \" \";\n"
		"var R = [1,2,3]; R.assign(void); out += \"arr=\" + R.count + \" \";\n"
		"var R2 = [1,2]; R2.assignStruct(void); out += \"arrS=\" + R2.count + \" \";\n"
		"var R3 = []; R3.assign([4,5]); out += \"arrNormal=\" + R3.count + \" \";\n"
		"var D4 = %[]; (Dictionary.assignStruct incontextof D4)(%[ z : 7 ]); out += \"dictNormal=\" + D4.z + \" \";\n"
		"try { (Dictionary.assignStruct incontextof D4)(5); out += \"int=diterima\"; } catch (e) { out += \"int=ditolak\"; }\n"
		"return out;\n");
	tTJSVariant r;
	try { engine->ExecScript(ttstr(script), &r); }
	catch (eTJSError &e) { printf("GAGAL: %s\n", narrow(e.GetMessage()).c_str()); return 1; }
	std::string got = narrow(ttstr(r));
	const char *want = "kelas=1110 dict=10 assignStruct=1 assign=1 assignNoClear=1 arr=0 arrS=0 arrNormal=2 dictNormal=7 int=ditolak";
	printf("hasil : %s\nharap : %s\n%s\n", got.c_str(), want, got == want ? "LULUS" : "GAGAL");
	return got == want ? 0 : 1;
}
