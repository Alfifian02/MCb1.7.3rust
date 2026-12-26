// [k2-S54] gfxEffect.dll : kelas gfxFire (tiruan; aslinya plugin Windows tertutup). Dipakai gfx_fire.tjs.
// Parameter yang ditulis skrip (coolStrength, forceV, dst.) dicatat ke log supaya tiruan bisa disetel dari data asli;
// saat ini belum ikut mempengaruhi simulasi karena satuannya tidak diketahui.
#include "ncbind/ncbind.hpp"
#include "DebugIntf.h"
#include "ThreadIntf.h"
#include "fire/K2Fire.h"
#include <chrono>
#include <map>
#include <string>
#include <vector>

#define NCB_MODULE_NAME TJS_W("gfxEffect.dll")

namespace {

struct LayerPixels { uint8_t *p; tjs_int pitch, w, h; };
static tjs_int64 layerInt(iTJSDispatch2 *o, const tjs_char *n) {
	tTJSVariant v;
	if (TJS_FAILED(o->PropGet(0, n, NULL, &v, o))) TVPThrowExceptionMessage(TJS_W("gfxFire: objek Layer diperlukan"));
	return v.AsInteger();
}
static LayerPixels pixels(const tTJSVariant &layer, bool write) {
	if (layer.Type() != tvtObject || !layer.AsObjectNoAddRef()) TVPThrowExceptionMessage(TJS_W("gfxFire: objek Layer diperlukan"));
	iTJSDispatch2 *o = layer.AsObjectNoAddRef();
	LayerPixels r;
	r.w = (tjs_int)layerInt(o, TJS_W("imageWidth")); r.h = (tjs_int)layerInt(o, TJS_W("imageHeight"));
	r.p = reinterpret_cast<uint8_t *>((intptr_t)layerInt(o, write ? TJS_W("mainImageBufferForWrite") : TJS_W("mainImageBuffer")));
	r.pitch = (tjs_int)layerInt(o, TJS_W("mainImageBufferPitch"));
	return r;
}

struct FireNative {
	k2fire::Fire fire;
	tTJSVariant target, table;
	std::vector<uint8_t> seed;
	int sw = 0, sh = 0, ox = 0, oy = 0;
	uint32_t lut[256];
	std::map<std::string, double> params;
	std::chrono::steady_clock::time_point last;
	bool started = false, logged = false;

	FireNative() { preset(2); }
	// 0 biru, 1 putih, 2 merah
	void preset(int kind) {
		for (int i = 0; i < 256; i++) {
			const int a = std::min(255, i * 3), x = std::min(255, i * 2), y = std::max(0, std::min(255, i * 2 - 200)), z = std::max(0, i * 2 - 256);
			const int r = kind == 2 ? x : kind == 0 ? z : x, g = kind == 2 ? y : kind == 0 ? y : x, b = kind == 2 ? z : x;
			lut[i] = ((uint32_t)a << 24) | (b << 16) | (g << 8) | r;   // [k2-S58] layer engine: R,G,B,A
		}
	}
	void readTable() {
		if (table.Type() != tvtObject) return;
		const LayerPixels t = pixels(table, false);
		if (!t.p || t.w < 2) return;
		for (int i = 0; i < 256; i++) memcpy(&lut[i], t.p + (size_t)(i * (t.w - 1) / 255) * 4, 4);
	}
	void placeSeed() {
		if (!seed.empty() && !fire.heat.empty()) fire.setSeed(seed.data(), (ptrdiff_t)sw * 4, sw, sh, ox, oy);
	}
	void cycle() {
		if (target.Type() != tvtObject) return;
		const LayerPixels t = pixels(target, true);
		if (!t.p || fire.heat.empty()) return;
		// kecepatan naik mengikuti waktu nyata (±60 langkah/dtk) walau layar lebih lambat
		const auto now = std::chrono::steady_clock::now();
		int steps = 1;
		if (started) steps = std::max(1, std::min(3, (int)(std::chrono::duration<double>(now - last).count() * 60 + 0.5)));
		last = now; started = true;
		for (int i = 0; i < steps; i++) fire.step();
		const int h = std::min(fire.th, (int)t.h);
		if (t.w < fire.tw) return;
		const int tasks = std::max(1, std::min<int>(TVPGetThreadNum(), h / 32));
		TVPExecThreadTask(tasks, [&](int i) { fire.render(t.p, t.pitch, lut, h * i / tasks, h * (i + 1) / tasks); });
		iTJSDispatch2 *o = target.AsObjectNoAddRef();
		o->FuncCall(0, TJS_W("update"), NULL, NULL, 0, NULL, o);
		if (!logged) {
			logged = true;
			std::string s = "[fire] ukuran " + std::to_string(fire.tw) + "x" + std::to_string(fire.th) + " benih " +
				std::to_string(sw) + "x" + std::to_string(sh) + " @" + std::to_string(ox) + "," + std::to_string(oy);
			for (auto &kv : params) s += " " + kv.first + "=" + std::to_string(kv.second);
			char hex[16];
			for (int i = 0; i < 256; i += 32) { snprintf(hex, sizeof(hex), " %08x", lut[i]); s += hex; }
			snprintf(hex, sizeof(hex), " %08x", lut[255]); s += hex;
			TVPAddLog(ttstr(s.c_str()));
		}
	}
};

static tjs_error TJS_INTF_METHOD factory_gfxFire(FireNative **result, tjs_int, tTJSVariant **, iTJSDispatch2 *) {
	*result = new FireNative();
	return TJS_S_OK;
}
#define K2_FN(name) static tjs_error TJS_INTF_METHOD gf_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, FireNative *s)
K2_FN(init) {
	if (n < 1) return TJS_E_BADPARAMCOUNT;
	s->target = *p[0];
	const LayerPixels t = pixels(s->target, false);
	if (t.w > 0 && t.h > 0 && t.w <= 8192 && t.h <= 8192) s->fire.resize(t.w, t.h);
	s->started = s->logged = false;
	return TJS_S_OK;
}
K2_FN(setFireSeed) {
	if (n < 1) return TJS_E_BADPARAMCOUNT;
	const LayerPixels t = pixels(*p[0], false);
	if (!t.p || t.w <= 0 || t.h <= 0) return TJS_S_OK;
	s->sw = t.w; s->sh = t.h; s->seed.resize((size_t)t.w * t.h * 4);
	for (int y = 0; y < t.h; y++) memcpy(&s->seed[(size_t)y * t.w * 4], t.p + (ptrdiff_t)y * t.pitch, (size_t)t.w * 4);
	s->placeSeed();
	return TJS_S_OK;
}
K2_FN(setFireSeedPos) {
	if (n < 2) return TJS_E_BADPARAMCOUNT;
	s->ox = (tjs_int)*p[0]; s->oy = (tjs_int)*p[1];
	s->placeSeed();
	return TJS_S_OK;
}
K2_FN(clearFireSeed) { s->seed.clear(); s->fire.clearSeed(); return TJS_S_OK; }
K2_FN(setCustomColorTable) { if (n >= 1) s->table = *p[0]; return TJS_S_OK; }
K2_FN(applyCustom) { s->readTable(); s->logged = false; return TJS_S_OK; }
K2_FN(applyBlue) { s->preset(0); return TJS_S_OK; }
K2_FN(applyWhite) { s->preset(1); return TJS_S_OK; }
K2_FN(applyRed) { s->preset(2); return TJS_S_OK; }
K2_FN(cycle) { s->cycle(); return TJS_S_OK; }

#define K2_PARAM(name) \
	static tjs_error TJS_INTF_METHOD get_##name(tTJSVariant *r, tjs_int, tTJSVariant **, FireNative *s) { if (r) *r = (tjs_real)s->params[#name]; return TJS_S_OK; } \
	static tjs_error TJS_INTF_METHOD set_##name(tTJSVariant *, tjs_int n, tTJSVariant **p, FireNative *s) { if (n >= 1) s->params[#name] = (tjs_real)*p[0]; return TJS_S_OK; }
K2_PARAM(scalingCoeff) K2_PARAM(textureFilterType) K2_PARAM(forceH) K2_PARAM(forceV) K2_PARAM(boundRangeH) K2_PARAM(boundRangeV)
K2_PARAM(numOfBlurForCoolMap) K2_PARAM(coolRange) K2_PARAM(coolStrength) K2_PARAM(coolParticleDensityDenominator)
K2_PARAM(coolParticleDensityNumerator) K2_PARAM(edgeSmoothing)

} // namespace

#define K2_M(name) NCB_METHOD_RAW_CALLBACK(name, &gf_##name, 0)
#define K2_P(name) NCB_PROPERTY_RAW_CALLBACK(name, &get_##name, &set_##name, 0)
NCB_REGISTER_CLASS_DIFFER(gfxFire, FireNative) {
	Factory(&factory_gfxFire);
	K2_M(init); K2_M(setFireSeed); K2_M(setFireSeedPos); K2_M(clearFireSeed); K2_M(setCustomColorTable);
	K2_M(applyCustom); K2_M(applyBlue); K2_M(applyWhite); K2_M(applyRed); K2_M(cycle);
	K2_P(scalingCoeff); K2_P(textureFilterType); K2_P(forceH); K2_P(forceV); K2_P(boundRangeH); K2_P(boundRangeV);
	K2_P(numOfBlurForCoolMap); K2_P(coolRange); K2_P(coolStrength); K2_P(coolParticleDensityDenominator);
	K2_P(coolParticleDensityNumerator); K2_P(edgeSmoothing);
}
