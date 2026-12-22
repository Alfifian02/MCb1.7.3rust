// Uji konversi psb::Value -> tTJSVariant (motion/PsbToTjs.h) di mesin TJS2 repo. Resource (Octet) tidak diuji di sini
// (butuh berkas PSB nyata); tipe lain diuji dengan pohon yang dibangun manual.
#include "tjsCommHead.h"
#include "tjs.h"
#include "tjsError.h"
#include "tjsMessage.h"
#include "motion/PsbToTjs.h"
#include <cstdio>
#include <cstring>
using namespace TJS;
namespace TJS { void TJSReleaseRegex(){}  void TVPConsoleLog(const tjs_char*m){ } }
ttstr TVPGetMessageByLocale(const std::string &k){ return ttstr(); }
unsigned int TVPGetRoughTickCount32(){ return 0; }

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if(!(c)) { fails++; printf("GAGAL baris %d: %s\n", __LINE__, #c); } } while(0)

static tTJSVariant getKey(const tTJSVariant &o, const tjs_char *k) { tTJSVariant r; iTJSDispatch2 *d = o.AsObjectNoAddRef(); d->PropGet(0, k, NULL, &r, d); return r; }
static tTJSVariant getIdx(const tTJSVariant &o, tjs_int i) { tTJSVariant r; iTJSDispatch2 *d = o.AsObjectNoAddRef(); d->PropGetByNum(0, i, &r, d); return r; }
static tjs_int count(const tTJSVariant &o) { tTJSVariant r = getKey(o, TJS_W("count")); return (tjs_int)r; }

int main() {
	psb::File f;   // tanpa berkas: hanya dipakai bila ada Res
	psb::Value root; root.t = psb::Value::Obj;
	auto add = [&](psb::Value &o, const char *k, const psb::Value &v) { o.o.push_back(std::make_pair(std::string(k), v)); };
	psb::Value v;
	v = psb::Value(); v.t = psb::Value::Int; v.i = 42;               add(root, "i", v);
	v = psb::Value(); v.t = psb::Value::Int; v.i = 5000000000LL;     add(root, "big", v);
	v = psb::Value(); v.t = psb::Value::Int; v.i = -7;               add(root, "neg", v);
	v = psb::Value(); v.t = psb::Value::Real; v.d = 1.5;             add(root, "r", v);
	v = psb::Value(); v.t = psb::Value::Bool; v.b = true;            add(root, "yes", v);
	v = psb::Value(); v.t = psb::Value::Bool; v.b = false;           add(root, "no", v);
	v = psb::Value();                                                add(root, "nul", v);
	v = psb::Value(); v.t = psb::Value::Str; v.s = "\xE3\x81\x93\xE3\x82\x93\xE3\x81\xAB\xE3\x81\xA1\xE3\x81\xAF";   add(root, "str", v);   // こんにちは
	psb::Value arr; arr.t = psb::Value::Arr;
	for (int k = 0; k < 3; k++) { psb::Value e; e.t = psb::Value::Obj; psb::Value lab; lab.t = psb::Value::Str; lab.s = std::string("sc") + char('0' + k); add(e, "label", lab); arr.a.push_back(e); }
	psb::Value sc; sc.t = psb::Value::Obj; add(sc, "scenes", arr); add(root, "root2", sc);
	// pohon terlalu dalam -> terpotong, tidak crash
	psb::Value deep; deep.t = psb::Value::Arr; psb::Value *cur = &deep;
	for (int k = 0; k < 300; k++) { cur->a.push_back(psb::Value()); cur = &cur->a[0]; cur->t = psb::Value::Arr; }
	add(root, "deep", deep);

	tTJSVariant t = psbtjs::convert(f, root);
	CHECK(t.Type() == tvtObject);
	CHECK((tjs_int)getKey(t, TJS_W("i")) == 42);
	{ tTJSVariant b = getKey(t, TJS_W("big")); CHECK(b.Type() == tvtInteger && (tjs_int64)b == 5000000000LL); }
	CHECK((tjs_int)getKey(t, TJS_W("neg")) == -7);
	CHECK((double)getKey(t, TJS_W("r")) == 1.5);
	CHECK((tjs_int)getKey(t, TJS_W("yes")) == 1);
	CHECK((tjs_int)getKey(t, TJS_W("no")) == 0);
	CHECK(getKey(t, TJS_W("nul")).Type() == tvtVoid);
	{ ttstr s(getKey(t, TJS_W("str"))); CHECK(s.GetLen() == 5 && s[0] == 0x3053 && s[4] == 0x306F); }
	tTJSVariant scenes = getKey(getKey(t, TJS_W("root2")), TJS_W("scenes"));
	CHECK(scenes.Type() == tvtObject && count(scenes) == 3);
	CHECK(ttstr(getKey(getIdx(scenes, 2), TJS_W("label"))) == TJS_W("sc2"));
	// batas kedalaman: 100 tingkat pertama ada, sisanya void
	{ tTJSVariant d = getKey(t, TJS_W("deep")); int depth = 0; while (d.Type() == tvtObject && count(d) > 0) { d = getIdx(d, 0); depth++; if (depth > 400) break; } CHECK(depth >= 90 && depth <= 105); }
	printf("pemeriksaan=%d gagal=%d\n%s\n", checks, fails, fails ? "GAGAL" : "LULUS");
	return fails ? 1 : 0;
}
