// textrender_stub.cpp -- textrender.dll : kelas global TextRenderBase (S20)
// Game (system/textrender.tjs): `class TextRender extends TextRenderBase` -- tanpa kelas ini teks cerita tidak tampil dan muncul
// 'Member "TextRenderBase" does not exist' (log 2026-12-23). Sumber plugin asli tidak tersedia publik; API disusun dari bytecode game:
//   setRenderSize(w,h), setOption(dict), setDefault(dict), clear(), render(teks, autoIndent, diff, all, ..), done(),
//   getCharacters(mulai, jumlah), renderLeft/Top/Right/Bottom; callback ke skrip: onGetTextWidth(teks, ukuran), onFontChange(dict).
// Karakter: {x,y,text,size,bold,italic,face,color,link,graph,edge,edgeColor,shadow,shadowColor,ruby}. Tata letak: textrender/TextLayout.h.
// S21 (dipindai dari SEMUA pemakai): fontScale, vertical, default*, setFont, resetFont, resetStyle, newline, renderOver/Count/Delay/Text,
//   calcShowCount(ms), getKeyWait(), dan per karakter `delay` (efek ketik) serta `cw`.
// ASUMSI: diff = ms per huruf, all > 0 = total ms; valign -1/0/1 = atas/tengah/bawah; tulis vertikal BELUM didukung.
// ASUMSI (belum terbukti di perangkat): arti argumen render selain teks, nama kunci default, dan bentuk ruby.
#include "ncbind/ncbind.hpp"
#include "tjsArray.h"
#include "tjsDictionary.h"
#include "textrender/TextLayout.h"
#include "DebugIntf.h"
#include "tjsDebug.h"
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
	k2text::Page<tjs_char> page;
	k2text::Layout<tjs_char> &layout = page.layout;
	k2text::Options opt;
	std::map<std::string, tTJSVariant> conf;   // gabungan setOption + setDefault
	double fontScale = 1.0, step = 0;      // step = ms per huruf
	bool &over = page.over;
	std::basic_string<tjs_char> fontFace;   // dari setFont(), sampai resetFont/resetStyle
	TextRenderBaseNative() { opt.width = 0; opt.height = 0; }
	tjs_int count() const { return (tjs_int)page.layout.chars.size(); }   // seluruh halaman
	tjs_int newCount() const { return (tjs_int)page.count(); }              // huruf render terakhir
	// [k2-S28] huruf lama pada halaman tampil seketika (jeda 0); hanya huruf baru yang diketik bertahap.
	// Skrip membersihkan layer lalu menggambar ulang daftar ini, jadi huruf lama WAJIB ikut dikembalikan.
	tjs_int delayOf(tjs_int i) const { tjs_int b = (tjs_int)page.base; return i < b ? 0 : (tjs_int)((i - b) * step); }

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
		// nama pendek ("align") dan nama default ("defaultAlign") = satu nilai
		static const char *keys[][2] = { {"bold","defaultBold"}, {"italic","defaultItalic"}, {"fontSize","defaultFontSize"}, {"size","defaultFontSize"},
			{"face","defaultFace"}, {"chColor","defaultChColor"}, {"color","defaultChColor"}, {"rubySize","defaultRubySize"}, {"rubyOffset","defaultRubyOffset"},
			{"shadow","defaultShadow"}, {"shadowColor","defaultShadowColor"}, {"edge","defaultEdge"}, {"edgeColor","defaultEdgeColor"},
			{"lineSpacing","defaultLineSpacing"}, {"pitch","defaultPitch"}, {"align","defaultAlign"}, {"valign","defaultValign"} };
		for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
			for (int j = 0; j < 2; j++) { tTJSVariant v; ttstr k(keys[i][j]); if (getMember(o, k.c_str(), v)) conf[keys[i][1]] = v; }
		tTJSVariant v;
		if (getMember(o, TJS_W("vertical"), v)) conf["vertical"] = v;
		if (getMember(o, TJS_W("ignore_delay"), v)) conf["ignore_delay"] = v;
	}
	int yShift() const {   // perataan vertikal
		int valign = confInt("defaultValign", nullptr, -1);
		if (valign < 0 || opt.height <= 0 || layout.chars.empty()) return 0;
		int bottom = 0; for (auto &c : layout.chars) if (c.y + c.st.size > bottom) bottom = c.y + c.st.size;
		int free = opt.height - bottom;
		return free <= 0 ? 0 : (valign == 0 ? free / 2 : free);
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
	s->page.setSize();
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD tr_setOption(tTJSVariant *, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	GET_SELF; if (n >= 1) s->readConfig(*p[0]); return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD tr_clear(tTJSVariant *, tjs_int, tTJSVariant **, iTJSDispatch2 *objthis) { GET_SELF; if (s->count()) TVPAddLog(ttstr(TJS_W("[k2text] clear obj=")) + ttstr((tjs_int)((tjs_uintptr_t)s & 0xFFFFF)) + TJS_W(" huruf=") + ttstr(s->count())); if (s->opt.height > 500 && s->count()) TVPAddLog(ttstr(TJS_W("[k2text] pemanggil clear: ")) + TJSGetStackTraceString(12, TJS_W(" <- "))); s->page.clear(); s->step = 0; return TJS_S_OK; }
static tjs_error TJS_INTF_METHOD tr_setFont(tTJSVariant *, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	GET_SELF; tTJSVariant v;
	if (n >= 1 && p[0]->Type() == tvtObject && getMember(p[0]->AsObjectNoAddRef(), TJS_W("face"), v)) s->fontFace = ttstr(v).c_str();
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD tr_resetFont(tTJSVariant *, tjs_int, tTJSVariant **, iTJSDispatch2 *objthis) { GET_SELF; s->fontFace.clear(); return TJS_S_OK; }
static tjs_error TJS_INTF_METHOD tr_newline(tTJSVariant *, tjs_int, tTJSVariant **, iTJSDispatch2 *objthis) {
	GET_SELF; s->layout.newline(s->opt, (int)(s->confInt("defaultFontSize", nullptr, 24) * s->fontScale)); return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD tr_calcShowCount(tTJSVariant *r, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	GET_SELF; tjs_int ms = n >= 1 && p[0]->Type() != tvtVoid ? (tjs_int)*p[0] : 0, k = 0;
	while (k < s->count() && s->delayOf(k) <= ms) k++;
	if (r) *r = k; return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD tr_getKeyWait(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *objthis) {
	GET_SELF; iTJSDispatch2 *a = TJSCreateArrayObject();   // kode tunggu-klik di tengah teks belum didukung -> kosong
	if (r) *r = tTJSVariant(a, a); a->Release(); return TJS_S_OK;
}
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
	def.size = s->confInt("defaultFontSize", nullptr, def.size);
	if (def.size <= 0) def.size = 24;
	def.size = (int)(def.size * s->fontScale + 0.5);
	if (s->conf1("defaultFace", nullptr, v)) { ttstr f(v); if (!f.IsEmpty() && f != TJS_W("user")) def.face = f.c_str(); }
	def.bold = s->confInt("defaultBold", nullptr, 0) != 0;
	def.italic = s->confInt("defaultItalic", nullptr, 0) != 0;
	def.color = (unsigned)s->confInt("defaultChColor", nullptr, 0xFFFFFF);
	def.shadow = s->confInt("defaultShadow", nullptr, 0) != 0;
	def.shadowColor = (unsigned)s->confInt("defaultShadowColor", nullptr, 0);
	def.edge = s->confInt("defaultEdge", nullptr, 0) != 0;
	def.edgeColor = (unsigned)s->confInt("defaultEdgeColor", nullptr, 0);
	s->opt.lineSpacing = s->confInt("defaultLineSpacing", nullptr, 4);
	s->opt.pitch = s->confInt("defaultPitch", nullptr, 0);
	s->opt.rubySize = (int)(s->confInt("defaultRubySize", nullptr, def.size * 2 / 5) * s->fontScale);
	s->opt.rubyOffset = s->confInt("defaultRubyOffset", nullptr, 0);
	s->opt.align = s->confInt("defaultAlign", nullptr, -1);

	if (!s->fontFace.empty()) def.face = s->fontFace;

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
	s->page.beginRender(WS(text.c_str()));
	bool fit = s->layout.append(WS(text.c_str()), def, s->opt, measure);
	// diagnosis penumpukan teks mode novel: urutan clear/render per objek
	TVPAddLog(ttstr(TJS_W("[k2text] render obj=")) + ttstr((tjs_int)((tjs_uintptr_t)s & 0xFFFFF)) + TJS_W(" total=") + ttstr(s->count()) +
		TJS_W(" y=") + ttstr((tjs_int)(s->layout.chars.empty() ? 0 : s->layout.chars.back().y)) + TJS_W(" area=") + ttstr((tjs_int)s->opt.width) + TJS_W("x") + ttstr((tjs_int)s->opt.height) + TJS_W(" teks=") + text);
	if (!fit) s->over = true;
	// render(teks, indent, diff, all, ..): waktu kemunculan huruf
	double diff = n >= 3 && p[2]->Type() != tvtVoid ? (tTVReal)*p[2] : 0;
	double all = n >= 4 && p[3]->Type() != tvtVoid ? (tTVReal)*p[3] : 0;
	s->step = s->confInt("ignore_delay", nullptr, 0) ? 0 : (all > 0 && s->newCount() > 0 ? all / s->newCount() : (diff > 0 ? diff : 0));
	if (result) *result = (tjs_int)(fit ? 1 : 0);
	return TJS_S_OK;
}

static tTJSVariant charToDict(const k2text::Ch<tjs_char> &c, const k2text::Options &o, tjs_int delay, int dy) {
	iTJSDispatch2 *d = TJSCreateDictionaryObject();
	setMember(d, TJS_W("x"), tTJSVariant((tjs_int)c.x));
	setMember(d, TJS_W("y"), tTJSVariant((tjs_int)(c.y + dy)));
	setMember(d, TJS_W("cw"), tTJSVariant((tjs_int)c.w));
	setMember(d, TJS_W("delay"), tTJSVariant((tjs_int)delay));
	setMember(d, TJS_W("vertical"), tTJSVariant((tjs_int)0));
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
		setMember(r, TJS_W("y"), tTJSVariant((tjs_int)(c.y + dy - o.rubySize - o.rubyOffset)));
		setMember(r, TJS_W("size"), tTJSVariant((tjs_int)o.rubySize));
		setMember(d, TJS_W("ruby"), tTJSVariant(r, r)); r->Release();
	} else setMember(d, TJS_W("ruby"), tTJSVariant());
	tTJSVariant out(d, d); d->Release(); return out;
}

static tjs_error TJS_INTF_METHOD tr_getCharacters(tTJSVariant *result, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	GET_SELF;
	tjs_int start = n >= 1 && p[0]->Type() != tvtVoid ? (tjs_int)*p[0] : 0;
	tjs_int count = n >= 2 && p[1]->Type() != tvtVoid ? (tjs_int)*p[1] : 0;
	tjs_int total = s->count();
	if (start < 0) start = 0;
	tjs_int end = count > 0 && start + count < total ? start + count : total;
	iTJSDispatch2 *a = TJSCreateArrayObject();
	for (tjs_int i = start, k = 0; i < end; i++, k++) { tTJSVariant e = charToDict(s->layout.chars[(size_t)i], s->opt, s->delayOf(i), s->yShift()); a->PropSetByNum(TJS_MEMBERENSURE, k, &e, a); }
	s->page.fresh = true;
	if (result) *result = tTJSVariant(a, a);
	a->Release();
	return TJS_S_OK;
}

static int bound(Self *s, int which) {
	if (s->count() <= 0) return 0;
	int v = which < 2 ? 1 << 28 : -(1 << 28);
	for (size_t i = s->page.base; i < s->layout.chars.size(); i++) {
		const auto &c = s->layout.chars[i];
		int q = which == 0 ? c.x : which == 1 ? c.y : which == 2 ? c.x + c.w : c.y + c.st.size;
		v = which < 2 ? (q < v ? q : v) : (q > v ? q : v);
	}
	return which & 1 ? v + s->yShift() : v;
}
#define BOUND_PROP(name, idx) \
static tjs_error TJS_INTF_METHOD tr_get_##name(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *objthis) { GET_SELF; if (r) *r = (tjs_int)bound(s, idx); return TJS_S_OK; }
BOUND_PROP(left, 0) BOUND_PROP(top, 1) BOUND_PROP(right, 2) BOUND_PROP(bottom, 3)
#define RO_PROP(name, expr) \
static tjs_error TJS_INTF_METHOD tr_get_##name(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *objthis) { GET_SELF; if (r) *r = expr; return TJS_S_OK; }
RO_PROP(renderOver, (tjs_int)s->over) RO_PROP(renderCount, s->count()) RO_PROP(renderDelay, s->delayOf(s->count()))
static tjs_error TJS_INTF_METHOD tr_get_renderText(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *objthis) {
	GET_SELF; WS out; int y = 0; bool first = true;
	for (auto &c : s->layout.chars) { if (!first && c.y != y) out += (tjs_char)'\n'; first = false; y = c.y; out += c.text; }
	if (r) *r = ttstr(out.c_str()); return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD tr_get_fontScale(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *objthis) { GET_SELF; if (r) *r = (tTVReal)s->fontScale; return TJS_S_OK; }
static tjs_error TJS_INTF_METHOD tr_set_fontScale(tTJSVariant *, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	GET_SELF; double v = n >= 1 && p[0]->Type() != tvtVoid ? (double)(tTVReal)*p[0] : 1.0;
	s->fontScale = v > 0 && v < 100 ? v : 1.0; return TJS_S_OK;   // juga menolak NaN
}
// properti yang tersimpan di conf (dibaca & ditulis skrip)
#define CONF_PROP(name, dflt) \
static tjs_error TJS_INTF_METHOD tr_get_##name(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *objthis) { GET_SELF; tTJSVariant v; if (r) *r = s->conf1(#name, nullptr, v) ? v : tTJSVariant(dflt); return TJS_S_OK; } \
static tjs_error TJS_INTF_METHOD tr_set_##name(tTJSVariant *, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) { GET_SELF; if (n >= 1) s->conf[#name] = *p[0]; return TJS_S_OK; }
CONF_PROP(vertical, (tjs_int)0) CONF_PROP(defaultFace, ttstr(TJS_W("user"))) CONF_PROP(defaultFontSize, (tjs_int)24) CONF_PROP(defaultLineSpacing, (tjs_int)4)
CONF_PROP(defaultRubySize, (tjs_int)10) CONF_PROP(defaultChColor, (tjs_int)0xFFFFFF) CONF_PROP(defaultAlign, (tjs_int)-1) CONF_PROP(defaultValign, (tjs_int)-1)
// [k2-S31] textrender.tjs:setDefaultFromMessageLayer menulis properti ini LANGSUNG ke objek (bukan lewat setDefault). Tanpa properti
// native, nilainya jadi anggota skrip yang tidak pernah dibaca render() -> teks isi selalu tanpa bayangan/garis tepi.
CONF_PROP(defaultBold, (tjs_int)0) CONF_PROP(defaultShadow, (tjs_int)0) CONF_PROP(defaultShadowColor, (tjs_int)0)
CONF_PROP(defaultEdge, (tjs_int)0) CONF_PROP(defaultEdgeColor, (tjs_int)0) CONF_PROP(defaultRubyOffset, (tjs_int)0) CONF_PROP(defaultPitch, (tjs_int)0)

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
	RawCallback(TJS_W("setFont"), &tr_setFont, 0);
	RawCallback(TJS_W("resetFont"), &tr_resetFont, 0);
	RawCallback(TJS_W("resetStyle"), &tr_resetFont, 0);
	RawCallback(TJS_W("newline"), &tr_newline, 0);
	RawCallback(TJS_W("calcShowCount"), &tr_calcShowCount, 0);
	RawCallback(TJS_W("getKeyWait"), &tr_getKeyWait, 0);
	RawCallback(TJS_W("renderOver"), &tr_get_renderOver, &tr_ro, 0);
	RawCallback(TJS_W("renderCount"), &tr_get_renderCount, &tr_ro, 0);
	RawCallback(TJS_W("renderDelay"), &tr_get_renderDelay, &tr_ro, 0);
	RawCallback(TJS_W("renderText"), &tr_get_renderText, &tr_ro, 0);
#define REG_RW(n) RawCallback(TJS_W(#n), &tr_get_##n, &tr_set_##n, 0)
	REG_RW(fontScale); REG_RW(vertical); REG_RW(defaultFace); REG_RW(defaultFontSize); REG_RW(defaultLineSpacing);
	REG_RW(defaultRubySize); REG_RW(defaultChColor); REG_RW(defaultAlign); REG_RW(defaultValign);
	REG_RW(defaultBold); REG_RW(defaultShadow); REG_RW(defaultShadowColor); REG_RW(defaultEdge); REG_RW(defaultEdgeColor);
	REG_RW(defaultRubyOffset); REG_RW(defaultPitch);
	RawCallback(TJS_W("renderLeft"), &tr_get_left, &tr_ro, 0);
	RawCallback(TJS_W("renderTop"), &tr_get_top, &tr_ro, 0);
	RawCallback(TJS_W("renderRight"), &tr_get_right, &tr_ro, 0);
	RawCallback(TJS_W("renderBottom"), &tr_get_bottom, &tr_ro, 0);
}
