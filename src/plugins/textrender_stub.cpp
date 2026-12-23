// textrender_stub.cpp -- textrender.dll : kelas global TextRenderBase (S20)
// Game (system/textrender.tjs): `class TextRender extends TextRenderBase` -- tanpa kelas ini teks cerita tidak tampil dan muncul
// 'Member "TextRenderBase" does not exist' (log 2026-12-23). Sumber plugin asli tidak tersedia publik; API disusun dari bytecode game:
//   setRenderSize(w,h), setOption(dict), setDefault(dict), clear(), render(teks, autoIndent, diff, all, ..), done(),
//   getCharacters(mulai, jumlah), renderLeft/Top/Right/Bottom; callback ke skrip: onGetTextWidth(teks, ukuran), onFontChange(dict).
// Karakter: {x,y,text,size,bold,italic,face,color,link,graph,edge,edgeColor,shadow,shadowColor,ruby}. Tata letak: textrender/TextLayout.h.
// ASUMSI (belum terbukti di perangkat): arti argumen render selain teks, nama kunci default, dan bentuk ruby.
#include "ncbind/ncbind.hpp"
#include "tjsArray.h"
#include "tjsDictionary.h"
#include "textrender/TextLayout.h"
#include <map>
#include <string>

#define NCB_MODULE_NAME TJS_W("textrender.dll")

namespace {

typedef std::basic_string<tjs_char> WS;

static bool getMember(iTJSDispatch2 *o, const tjs_char *name, tTJSVariant &v) {
	v.Clear();
	return o && TJS_SUCCEEDED(o->PropGet(TJS_MEMBERMUSTEXIST, name, NULL, &v, o)) && v.Type() != tvtVoid;
}
static void setMember(iTJSDispatch2 *d, const tjs_char *name, const tTJSVariant &v) { d->PropSet(TJS_MEMBERENSURE, name, NULL, &v, d); }

struct TextRenderBaseNative {
	k2text::Layout<tjs_char> layout;
	k2text::Options opt;
	std::map<std::string, tTJSVariant> conf;   // gabungan setOption + setDefault
	TextRenderBaseNative() { opt.width = 0; opt.height = 0; }

	bool conf1(const char *a, const char *b, tTJSVariant &out) const {
		std::map<std::string, tTJSVariant>::const_iterator it = conf.find(a);
		if (it == conf.end() && b) it = conf.find(b);
		if (it == conf.end() || it->second.Type() == tvtVoid) return false;
		out = it->second; return true;
	}
	int confInt(const char *a, const char *b, int def) const { tTJSVariant v; return conf1(a, b, v) ? (int)(tjs_int)v : def; }

	void readConfig(const tTJSVariant &dict) {
		if (dict.Type() != tvtObject) return;
		iTJSDispatch2 *o = dict.AsObjectNoAddRef(); if (!o) return;
		static const char *keys[] = { "bold", "italic", "fontSize", "size", "face", "chColor", "color", "rubySize", "rubyOffset", "shadow", "shadowColor",
			"edge", "edgeColor", "lineSpacing", "pitch", "align", "defaultBold", "defaultItalic", "defaultFontSize", "defaultFace", "defaultChColor",
			"defaultRubySize", "defaultRubyOffset", "defaultShadow", "defaultShadowColor", "defaultEdge", "defaultEdgeColor", "defaultLineSpacing",
			"defaultPitch", "defaultAlign" };
		for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
			tTJSVariant v; ttstr k(keys[i]);
			if (getMember(o, k.c_str(), v)) conf[keys[i]] = v;
		}
	}
};

typedef TextRenderBaseNative Self;
static Self *self_(iTJSDispatch2 *o) { return ncbInstanceAdaptor<Self>::GetNativeInstance(o); }
#define GET_SELF Self *s = self_(objthis); if (!s) return TJS_E_NATIVECLASSCRASH

static tjs_error TJS_INTF_METHOD factory_TextRender(Self **result, tjs_int, tTJSVariant **, iTJSDispatch2 *) { *result = new Self(); return TJS_S_OK; }

static tjs_error TJS_INTF_METHOD tr_setRenderSize(tTJSVariant *, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	GET_SELF; if (n < 2) return TJS_E_BADPARAMCOUNT;
	s->opt.width = p[0]->Type() == tvtVoid ? 0 : (int)(tjs_int)*p[0];
	s->opt.height = p[1]->Type() == tvtVoid ? 0 : (int)(tjs_int)*p[1];
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD tr_setOption(tTJSVariant *, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	GET_SELF; if (n >= 1) s->readConfig(*p[0]); return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD tr_clear(tTJSVariant *, tjs_int, tTJSVariant **, iTJSDispatch2 *objthis) { GET_SELF; s->layout.clear(); return TJS_S_OK; }
static tjs_error TJS_INTF_METHOD tr_done(tTJSVariant *, tjs_int, tTJSVariant **, iTJSDispatch2 *) { return TJS_S_OK; }

static tjs_error TJS_INTF_METHOD tr_render(tTJSVariant *result, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	GET_SELF; if (n < 1) return TJS_E_BADPARAMCOUNT;
	if (result) *result = (tjs_int)1;
	if (p[0]->Type() == tvtVoid) return TJS_S_OK;
	ttstr text(*p[0]);

	k2text::Style<tjs_char> def;
	tTJSVariant v, fontVar;
	iTJSDispatch2 *font = nullptr;
	if (getMember(objthis, TJS_W("font"), fontVar) && fontVar.Type() == tvtObject) font = fontVar.AsObjectNoAddRef();
	if (font && getMember(font, TJS_W("height"), v)) def.size = (int)(tjs_int)v;
	if (font && getMember(font, TJS_W("face"), v)) def.face = ttstr(v).c_str();
	def.size = s->confInt("defaultFontSize", "fontSize", s->confInt("size", nullptr, def.size));
	if (def.size <= 0) def.size = 24;
	if (s->conf1("defaultFace", "face", v)) { ttstr f(v); if (!f.IsEmpty() && f != TJS_W("user")) def.face = f.c_str(); }
	def.bold = s->confInt("defaultBold", "bold", 0) != 0;
	def.italic = s->confInt("defaultItalic", "italic", 0) != 0;
	def.color = (unsigned)s->confInt("defaultChColor", "chColor", s->confInt("color", nullptr, 0xFFFFFF));
	def.shadow = s->confInt("defaultShadow", "shadow", 0) != 0;
	def.shadowColor = (unsigned)s->confInt("defaultShadowColor", "shadowColor", 0);
	def.edge = s->confInt("defaultEdge", "edge", 0) != 0;
	def.edgeColor = (unsigned)s->confInt("defaultEdgeColor", "edgeColor", 0);
	s->opt.lineSpacing = s->confInt("defaultLineSpacing", "lineSpacing", 4);
	s->opt.pitch = s->confInt("defaultPitch", "pitch", 0);
	s->opt.rubySize = s->confInt("defaultRubySize", "rubySize", def.size * 2 / 5);
	s->opt.rubyOffset = s->confInt("defaultRubyOffset", "rubyOffset", 0);
	s->opt.align = s->confInt("defaultAlign", "align", -1);

	bool curBold = def.bold, curItalic = def.italic; WS curFace = def.face;
	bool notified = false;
	auto measure = [&](const WS &ch, const k2text::Style<tjs_char> &st) -> int {
		if (!notified || st.bold != curBold || st.italic != curItalic || st.face != curFace) {
			notified = true; curBold = st.bold; curItalic = st.italic; curFace = st.face;
			if (!st.face.empty()) {
				iTJSDispatch2 *d = TJSCreateDictionaryObject();
				setMember(d, TJS_W("face"), tTJSVariant(ttstr(st.face.c_str())));
				setMember(d, TJS_W("bold"), tTJSVariant((tjs_int)st.bold));
				setMember(d, TJS_W("italic"), tTJSVariant((tjs_int)st.italic));
				tTJSVariant arg(d, d); d->Release(); tTJSVariant *a[1] = { &arg };
				objthis->FuncCall(0, TJS_W("onFontChange"), NULL, NULL, 1, a, objthis);
			}
		}
		tTJSVariant t(ttstr(ch.c_str())), sz((tjs_int)st.size), r; tTJSVariant *a[2] = { &t, &sz };
		if (TJS_SUCCEEDED(objthis->FuncCall(0, TJS_W("onGetTextWidth"), NULL, &r, 2, a, objthis)) && r.Type() != tvtVoid) return (int)(tjs_int)r;
		return (unsigned)ch[0] < 0x2E80 ? st.size * 11 / 20 : st.size;   // cadangan bila callback tidak ada
	};
	bool fit = s->layout.append(WS(text.c_str()), def, s->opt, measure);
	if (result) *result = (tjs_int)(fit ? 1 : 0);
	return TJS_S_OK;
}

static tTJSVariant charToDict(const k2text::Ch<tjs_char> &c, const k2text::Options &o) {
	iTJSDispatch2 *d = TJSCreateDictionaryObject();
	setMember(d, TJS_W("x"), tTJSVariant((tjs_int)c.x));
	setMember(d, TJS_W("y"), tTJSVariant((tjs_int)c.y));
	setMember(d, TJS_W("text"), tTJSVariant(ttstr(c.text.c_str())));
	setMember(d, TJS_W("size"), tTJSVariant((tjs_int)c.st.size));
	setMember(d, TJS_W("bold"), tTJSVariant((tjs_int)c.st.bold));
	setMember(d, TJS_W("italic"), tTJSVariant((tjs_int)c.st.italic));
	setMember(d, TJS_W("face"), tTJSVariant(ttstr(c.st.face.c_str())));
	setMember(d, TJS_W("color"), tTJSVariant((tjs_int64)c.st.color));
	setMember(d, TJS_W("link"), tTJSVariant(ttstr(TJS_W(""))));
	setMember(d, TJS_W("graph"), tTJSVariant((tjs_int)0));
	setMember(d, TJS_W("edge"), tTJSVariant((tjs_int)c.st.edge));
	setMember(d, TJS_W("edgeColor"), tTJSVariant((tjs_int64)c.st.edgeColor));
	setMember(d, TJS_W("shadow"), tTJSVariant((tjs_int)c.st.shadow));
	setMember(d, TJS_W("shadowColor"), tTJSVariant((tjs_int64)c.st.shadowColor));
	if (!c.ruby.empty()) {
		iTJSDispatch2 *r = TJSCreateDictionaryObject();
		int rw = (int)c.ruby.size() * o.rubySize;
		setMember(r, TJS_W("text"), tTJSVariant(ttstr(c.ruby.c_str())));
		setMember(r, TJS_W("x"), tTJSVariant((tjs_int)(c.x + (c.w - rw) / 2)));
		setMember(r, TJS_W("y"), tTJSVariant((tjs_int)(c.y - o.rubySize - o.rubyOffset)));
		setMember(r, TJS_W("size"), tTJSVariant((tjs_int)o.rubySize));
		setMember(d, TJS_W("ruby"), tTJSVariant(r, r)); r->Release();
	} else setMember(d, TJS_W("ruby"), tTJSVariant());
	tTJSVariant out(d, d); d->Release(); return out;
}

static tjs_error TJS_INTF_METHOD tr_getCharacters(tTJSVariant *result, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	GET_SELF;
	tjs_int start = n >= 1 && p[0]->Type() != tvtVoid ? (tjs_int)*p[0] : 0;
	tjs_int count = n >= 2 && p[1]->Type() != tvtVoid ? (tjs_int)*p[1] : 0;
	tjs_int total = (tjs_int)s->layout.chars.size();
	if (start < 0) start = 0;
	tjs_int end = count > 0 && start + count < total ? start + count : total;
	iTJSDispatch2 *a = TJSCreateArrayObject();
	for (tjs_int i = start, k = 0; i < end; i++, k++) { tTJSVariant e = charToDict(s->layout.chars[(size_t)i], s->opt); a->PropSetByNum(TJS_MEMBERENSURE, k, &e, a); }
	if (result) *result = tTJSVariant(a, a);
	a->Release();
	return TJS_S_OK;
}

static int bound(Self *s, int which) {
	if (s->layout.chars.empty()) return 0;
	int v = which < 2 ? 1 << 28 : -(1 << 28);
	for (auto &c : s->layout.chars) {
		int q = which == 0 ? c.x : which == 1 ? c.y : which == 2 ? c.x + c.w : c.y + c.st.size;
		v = which < 2 ? (q < v ? q : v) : (q > v ? q : v);
	}
	return v;
}
#define BOUND_PROP(name, idx) \
static tjs_error TJS_INTF_METHOD tr_get_##name(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *objthis) { GET_SELF; if (r) *r = (tjs_int)bound(s, idx); return TJS_S_OK; }
BOUND_PROP(left, 0) BOUND_PROP(top, 1) BOUND_PROP(right, 2) BOUND_PROP(bottom, 3)
static tjs_error TJS_INTF_METHOD tr_ro(tTJSVariant *, tjs_int, tTJSVariant **, iTJSDispatch2 *) { return TJS_E_ACCESSDENYED; }

} // namespace

NCB_REGISTER_CLASS_DIFFER(TextRenderBase, TextRenderBaseNative) {
	Factory(&factory_TextRender);
	RawCallback(TJS_W("setRenderSize"), &tr_setRenderSize, 0);
	RawCallback(TJS_W("setOption"), &tr_setOption, 0);
	RawCallback(TJS_W("setDefault"), &tr_setOption, 0);
	RawCallback(TJS_W("clear"), &tr_clear, 0);
	RawCallback(TJS_W("done"), &tr_done, 0);
	RawCallback(TJS_W("render"), &tr_render, 0);
	RawCallback(TJS_W("getCharacters"), &tr_getCharacters, 0);
	RawCallback(TJS_W("renderLeft"), &tr_get_left, &tr_ro, 0);
	RawCallback(TJS_W("renderTop"), &tr_get_top, &tr_ro, 0);
	RawCallback(TJS_W("renderRight"), &tr_get_right, &tr_ro, 0);
	RawCallback(TJS_W("renderBottom"), &tr_get_bottom, &tr_ro, 0);
}
