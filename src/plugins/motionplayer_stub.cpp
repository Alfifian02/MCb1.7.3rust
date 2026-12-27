// motionplayer_stub.cpp  --  Motion.* : renderer perangkat lunak untuk .mtn (S19) + stub logging untuk sisanya
//
// Sejarah: Fase 0 = stub logging murni (tidak merender). S19 = Motion.ResourceManager dan Motion.Player
// (jalur non-D3D, berkas .mtn) sekarang NYATA: dimuat lewat storage engine, diparse MotionCore.h, digambar
// ke Layer oleh MotionRender.h. EmotePlayer (.psb emote), D3DAdaptor, SeparateLayerAdaptor tetap stub logging.
//
// DASAR PROTOKOL (bytecode skrip game: system/affinesourcemotion.tjs, motion.tjs, mainwindow.tjs; dibongkar tjs2dis.py):
//  - motion.tjs: new Motion.ResourceManager(window, cacheSize) -> rm.load(path) / rm.unload(path) / rm.clearCache()
//    pada INSTANCE. (Bug S17-S18: semua method RM terdaftar TJS_STATICMEMBER sehingga tidak disalin ke instance
//    -> `Member "load" does not exist`. Diperbaiki di sini.)
//  - createPlayer (non-emote): new Motion.Player(rm); player.chara = <objek>; player.play(<label>, PlayFlagForce).
//    Player TIDAK diberi path: `chara` (nama objek di PSB) dicari di semua resource yang sudah di-load.
//  - _drawAffine: hanya bila player.motion != ''; progress(_interval ms) [ms*60/1000 = frame -> 60 fps TERVERIFIKASI];
//    setDrawAffineTranslateMatrix(m11,m21,m12,m22,m14,m24); draw(motionWorkLayer). motionWorkLayer = Layer biasa
//    (ltAlpha) seukuran layar yang sudah di-fillRect(neutralColor) oleh game; kita menggambar ke buffer-nya.
//  - updateFlip: playing true->false memicu onMotionStop; canSync = (loopTime < 0 && playing); skipToSync()/progress(1).
//
// ASUMSI yang masih perlu bukti dari log perangkat (cari baris "[motion]"):
//  1. Matriks akhir = M(game) * Translate(W/2,H/2) dengan W,H = screenSize berkas. (D3DAdaptor dibuat dengan origin =
//     pusat layar; uji golden origin tengah cocok dengan screenshot.) Bila matriks tidak pernah di-set: identitas.
//  2. `motion` (getter) = label yang sedang/baru diputar ('' bila belum/ sudah stop()); setelah motion tanpa loop
//     selesai, frame terakhir ditahan dan `playing` false.
//  3. `chara` default = root.label PSB.
//  4. animating == playing.
//  5. Belum ada: mask/stencil (layer tipe 12), blend mode `bm`, tint `color`, mesh/bezier, variable, emote.
//  6. cacheSize RM diabaikan (tekstur terdekode bertahan sampai unload/clearCache).
#include "ncbind/ncbind.hpp"
#include "StorageIntf.h"
#include "BinaryStream.h"
#include "tjsArray.h"
#include "tjsDictionary.h"
#include "motion/MotionRender.h"
#include "LayerIntf.h"
#include "LayerBitmapIntf.h"
#include "RenderManager.h"
#include "k2perf.h"   // [k2-S66]
#include <set>
#include <map>
#include <string>
#include <chrono>

#define NCB_MODULE_NAME TJS_W("motionplayer.dll")

// ---------------------------------------------------------------- logging
static std::map<std::string, int> g_counts;

static ttstr fmtVar(const tTJSVariant &v) {
	switch (v.Type()) {
	case tvtVoid:    return ttstr(TJS_W("void"));
	case tvtObject:  return ttstr(TJS_W("<object>"));
	case tvtOctet:   return ttstr(TJS_W("<octet>"));
	case tvtString:  return ttstr(TJS_W("\"")) + ttstr(v) + ttstr(TJS_W("\""));
	default:         return ttstr(v); // integer / real
	}
}

// Catat 20 panggilan pertama tiap member, lalu tiap kelipatan 500.
static bool shouldLog(const char *name, int &count) {
	count = ++g_counts[name];
	return count <= 20 || (count % 500) == 0;
}

static void logCall(const char *name, tjs_int n, tTJSVariant **p, const char *kind = "call") {
	int c;
	if (!shouldLog(name, c)) return;
	ttstr line(TJS_W("[motion] "));
	for (const char *s = name; *s; ++s) line += ttstr(tjs_char(*s));
	line += ttstr(TJS_W("("));
	for (tjs_int i = 0; i < n; ++i) {
		if (i) line += ttstr(TJS_W(", "));
		line += fmtVar(*p[i]);
	}
	line += ttstr(TJS_W(")"));
	line += ttstr(TJS_W(" #")) + ttstr((tjs_int)c);
	if (kind[0] != 'c') { line += ttstr(TJS_W(" ")); for (const char *s = kind; *s; ++s) line += ttstr(tjs_char(*s)); }
	TVPAddLog(line);
}

// ---------------------------------------------------------------- konversi string (UTF-8 <-> tjs_char)
static std::string toUtf8(const ttstr &s) {
	std::string out;
	const tjs_char *c = s.c_str();
	for (; *c; ++c) {
		unsigned long u = (unsigned long)*c;
		if (sizeof(tjs_char) == 2 && u >= 0xD800 && u < 0xDC00 && c[1] >= 0xDC00 && c[1] < 0xE000) {
			u = 0x10000 + ((u - 0xD800) << 10) + ((unsigned long)c[1] - 0xDC00); ++c;
		}
		if (u < 0x80) out += (char)u;
		else if (u < 0x800) { out += (char)(0xC0 | (u >> 6)); out += (char)(0x80 | (u & 0x3F)); }
		else if (u < 0x10000) { out += (char)(0xE0 | (u >> 12)); out += (char)(0x80 | ((u >> 6) & 0x3F)); out += (char)(0x80 | (u & 0x3F)); }
		else { out += (char)(0xF0 | (u >> 18)); out += (char)(0x80 | ((u >> 12) & 0x3F)); out += (char)(0x80 | ((u >> 6) & 0x3F)); out += (char)(0x80 | (u & 0x3F)); }
	}
	return out;
}

static ttstr utf8ToTtstr(const std::string &s) {
	std::basic_string<tjs_char> w;
	for (size_t i = 0; i < s.size();) {
		unsigned char c = (unsigned char)s[i]; unsigned long u; int extra;
		if (c < 0x80) { u = c; extra = 0; }
		else if ((c & 0xE0) == 0xC0) { u = c & 0x1F; extra = 1; }
		else if ((c & 0xF0) == 0xE0) { u = c & 0x0F; extra = 2; }
		else if ((c & 0xF8) == 0xF0) { u = c & 0x07; extra = 3; }
		else { u = 0xFFFD; extra = 0; }
		i++;
		for (int k = 0; k < extra && i < s.size(); k++, i++) u = (u << 6) | ((unsigned char)s[i] & 0x3F);
		if (sizeof(tjs_char) == 2 && u >= 0x10000) { u -= 0x10000; w += (tjs_char)(0xD800 + (u >> 10)); w += (tjs_char)(0xDC00 + (u & 0x3FF)); }
		else w += (tjs_char)u;
	}
	return ttstr(w.c_str());
}

static void logMsg(const std::string &msg) {   // satu baris [motion] bebas (UTF-8)
	TVPAddLog(ttstr(TJS_W("[motion] ")) + utf8ToTtstr(msg));
}

// ---------------------------------------------------------------- psb::Value -> tTJSVariant (untuk `metadata`)
static tTJSVariant psbToVariant(const psb::Value &v, int depth) {
	switch (v.t) {
	case psb::Value::Bool: return tTJSVariant((tjs_int)(v.b ? 1 : 0));
	case psb::Value::Int:  return tTJSVariant((tjs_int64)v.i);
	case psb::Value::Real: return tTJSVariant((double)v.d);
	case psb::Value::Str:  return tTJSVariant(utf8ToTtstr(v.s));
	case psb::Value::Arr: {
		if (depth > 12) return tTJSVariant();
		iTJSDispatch2 *a = TJSCreateArrayObject();
		for (size_t i = 0; i < v.a.size(); i++) { tTJSVariant e = psbToVariant(v.a[i], depth + 1); a->PropSetByNum(TJS_MEMBERENSURE, (tjs_int)i, &e, a); }
		tTJSVariant r(a, a); a->Release(); return r;
	}
	case psb::Value::Obj: {
		if (depth > 12) return tTJSVariant();
		iTJSDispatch2 *d = TJSCreateDictionaryObject();
		for (size_t i = 0; i < v.o.size(); i++) { tTJSVariant e = psbToVariant(v.o[i].second, depth + 1); d->PropSet(TJS_MEMBERENSURE, utf8ToTtstr(v.o[i].first).c_str(), NULL, &e, d); }
		tTJSVariant r(d, d); d->Release(); return r;
	}
	default: return tTJSVariant();   // Null, Res (biner) -> void
	}
}

// ---------------------------------------------------------------- registri resource (satu proses, satu game)
static std::map<std::string, std::shared_ptr<motion::Scene> > g_scenes;
static std::shared_ptr<motion::Scene> g_lastScene;

static std::shared_ptr<motion::Scene> sceneForChara(const std::string &chara) {
	if (chara.empty()) return nullptr;
	if (g_lastScene && g_lastScene->objects() && g_lastScene->objects()->get(chara.c_str())) return g_lastScene;
	for (std::map<std::string, std::shared_ptr<motion::Scene> >::iterator it = g_scenes.begin(); it != g_scenes.end(); ++it)
		if (it->second->objects() && it->second->objects()->get(chara.c_str())) return it->second;
	return nullptr;
}

static double msNow() {
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// ---------------------------------------------------------------- akses buffer Layer
struct LayerBuf { uint8_t *buf = nullptr; int w = 0, h = 0; ptrdiff_t pitch = 0; };

static bool getLayerBuf(iTJSDispatch2 *lay, LayerBuf &b) {
	if (!lay) return false;
	tTJSVariant v;
	if (TJS_FAILED(lay->PropGet(0, TJS_W("imageWidth"), NULL, &v, lay))) return false;
	b.w = (int)(tjs_int64)v;
	if (TJS_FAILED(lay->PropGet(0, TJS_W("imageHeight"), NULL, &v, lay))) return false;
	b.h = (int)(tjs_int64)v;
	if (TJS_FAILED(lay->PropGet(0, TJS_W("mainImageBufferForWrite"), NULL, &v, lay))) return false;
	b.buf = (uint8_t *)(intptr_t)(tjs_int64)v;
	if (TJS_FAILED(lay->PropGet(0, TJS_W("mainImageBufferPitch"), NULL, &v, lay))) return false;
	b.pitch = (ptrdiff_t)(tjs_int64)v;
	return b.buf != nullptr && b.w > 0 && b.h > 0;
}

// [k2-S27] Unggah satu frame penuh ke Layer TANPA membaca isi lama. Di renderer OpenGL, mainImageBufferForWrite membaca balik
// seluruh tekstur dari GPU (glReadPixels) pada tiap frame; jalur ini menghindarinya bila frame menutup seluruh layer.
static tTJSNI_BaseLayer *layerForUpload(iTJSDispatch2 *obj, int &w, int &h) {
	tTJSNI_BaseLayer *lay = nullptr;
	if (!obj || TJS_FAILED(obj->NativeInstanceSupport(TJS_NIS_GETINSTANCE, tTJSNC_Layer::ClassID, (iTJSNativeInstance **)&lay)) || !lay) return nullptr;
	if (!lay->GetMainImage()) return nullptr;
	w = (int)lay->GetMainImage()->GetWidth(); h = (int)lay->GetMainImage()->GetHeight();
	return w > 0 && h > 0 ? lay : nullptr;
}
static bool uploadFrame(tTJSNI_BaseLayer *lay, const uint8_t *px, int w, int h) {
	tTVPRect rc(0, 0, w, h);
	iTVPTexture2D *tex = lay->GetMainImage()->GetTextureForRender(false, &rc);
	if (!tex) return false;
	tex->Update(px, TVPTextureFormat::RGBA, w * 4, rc);
	lay->SetImageModified(true);
	return true;
}

// ---------------------------------------------------------------- kelas native
struct MotionPlayerStub;
static std::set<MotionPlayerStub *> g_players;   // [k2-S66] hanya untuk menghitung memori
struct MotionPlayerStub {
	~MotionPlayerStub() { g_players.erase(this); }
	std::map<std::string, tTJSVariant> props; // nilai terakhir yang di-set game (properti yang belum nyata)
	motion::Playback pb;
	std::string chara;
	double mat[6];                  // m11,m12,m14,m21,m22,m24 (dari setDrawAffineTranslateMatrix)
	bool matSet;
	// cache frame statis: gambar yang sama berulang (progress(0)) tidak dirender ulang
	struct Key { const motion::Scene *sc; std::string label; double t; double m[6]; int w, h; bool valid; Key() : sc(nullptr), t(0), w(0), h(0), valid(false) { for (int i = 0; i < 6; i++) m[i] = 0; } } lastKey;
	std::vector<uint8_t> cache; bool cacheValid;
	unsigned draws = 0;   // diagnosis: jumlah draw sejak play()
	std::vector<uint8_t> frame; bool frameValid = false;   // [k2-S27] frame penuh untuk diunggah
	Key frameKey;
	MotionPlayerStub() : matSet(false), cacheValid(false) { g_players.insert(this); mat[0] = 1; mat[1] = 0; mat[2] = 0; mat[3] = 0; mat[4] = 1; mat[5] = 0; }
};
// [k2-S66] SEMENTARA: memori yang ditahan motion, dicatat bersama "[k2mem] rinci"
std::string K2MotionMemInfo() {
	size_t berkas = 0, ikon = 0, buf = 0;
	for (auto &it : g_scenes) { berkas += it.second->file.bytes(); ikon += it.second->decodedBytes; }
	for (MotionPlayerStub *p : g_players) buf += p->cache.capacity() + p->frame.capacity();
	char t[160];
	snprintf(t, sizeof t, "[k2mem] motion(MB) scene=%zu berkas=%.1f ikon=%.1f pemain=%zu buffer=%.1f",
		g_scenes.size(), berkas / 1048576.0, ikon / 1048576.0, g_players.size(), buf / 1048576.0);
	return t;
}
struct MotionEmotePlayerStub { // Motion.EmotePlayer: anggota sama dengan Player (semua logging)
	std::map<std::string, tTJSVariant> props;
};
struct MotionResourceManagerStub { double cacheSize = 0; };
struct MotionD3DAdaptorStub { std::map<std::string, tTJSVariant> props; };
struct MotionSeparateLayerAdaptorStub { std::map<std::string, tTJSVariant> props; };
struct MotionStub {};

// ---------------------------------------------------------------- daftar member (X-macro)
// Method Motion.Player yang NYATA (S19): ditulis tangan di bawah.
#define PLAYER_METHODS_REAL(X) X(play) X(stop) X(skip) X(skipToSync) X(progress) X(draw) X(setDrawAffineTranslateMatrix) X(setVariable) X(getVariable)

// Method Motion.Player yang masih logging saja.
#define PLAYER_METHODS_LOG(X) \
	X(setMirror) X(setBustScale) X(setHairScale) X(setPartsScale) \
	X(getVariableRange) X(getVariableFrameList) \
	X(getMainTimelineLabelList) X(getDiffTimelineLabelList) X(getLoopTimeline) \
	X(getTimelinePlaying) X(getPlayingTimelineInfoList) \
	X(isSelectorTarget) X(deactivateSelectorTarget) X(getCommandList) \
	X(getCameraOffset) X(setCameraOffset) X(modifyRoot) \
	X(setFlip) X(setOpacity) X(setVisible) X(setSlant) X(setZoom) \
	X(getLayerNames) X(getLayerMotion) X(getLayerGetter) X(getLayerGetterList) \
	X(releaseSyncWait) X(calcViewParam) \
	X(setStereovisionCameraPosition) X(useD3D) \
	X(serialize) X(unserialize) \
	X(initPhysics) X(startWind) X(setCoord) X(setScale) X(setRotate) X(setRot) X(setColor) \
	X(playTimeline) X(stopTimeline) X(fadeOutTimeline) X(isTimelinePlaying) \
	X(setTimelineBlendRatio) X(getTimelineBlendRatio) \
	X(getMainTimelineLabelAt) X(getDiffTimelineLabelAt) \
	X(getPlayingTimelineLabelAt) X(getPlayingTimelineFlagsAt) \
	X(countMainTimelines) X(countDiffTimelines) X(countPlayingTimelines)

// EmotePlayer memakai semuanya sebagai logging.
#define PLAYER_METHODS(X) PLAYER_METHODS_LOG(X) PLAYER_METHODS_REAL(X)

// Properti Player yang NYATA: animating, playing, loopTime, chara, motion (tulis tangan).
// Properti yang disimpan & dikembalikan apa adanya:
#define PLAYER_PROPS_LOG(X) \
	X(debugPrint) X(queuing) X(directEdit) X(selectorEnabled) \
	X(tickCount) X(frameTickCount) X(cameraActive) X(stereovisionActive) \
	X(resourceManager) X(stealthChara) X(stealthMotion) X(defaultSyncActive) \
	X(defaultTransformOrder) X(outsideFactor) X(syncActive) \
	X(syncWaiting) X(hasCamera) X(hitThreshold) \
	X(tags) X(scale) \
	X(bustScale) X(hairScale) X(partsScale) X(meshDivisionRatio) X(outline) X(smoothing) \
	X(speed) X(colorWeight) X(completionType) X(maskMode)
// Untuk EmotePlayer semua tersimpan (+ `motion`, dibaca game: kosong = tidak ada motion).
#define PLAYER_PROPS_EMOTE_EXTRA(X) X(animating) X(playing) X(loopTime) X(chara) X(motion) X(variableKeys)
#define PLAYER_PROPS(X) PLAYER_PROPS_LOG(X) PLAYER_PROPS_EMOTE_EXTRA(X)

// Method ResourceManager. Instance (S19: sebelumnya salah terdaftar statis): unload, load, clearCache NYATA;
// sisanya logging. Dua method dekripsi PSB bersifat global -> statis (TEBAKAN).
// S19b: setClearColor, captureCanvas, unloadUnusedTextures, canvasCaptureEnabled, clearEnabled TERBUKTI milik D3DAdaptor
// (mainwindow.tjs: _motionD3DAdaptor.canvasCaptureEnabled/setClearColor; affinesourcemotion.tjs: motionD3DAdaptor.clearEnabled,
// captureCanvas(motionWorkLayer), unloadUnusedTextures()); S17 salah menaruhnya di ResourceManager -> dipindah.
// Sisanya belum diketahui pemiliknya (tidak muncul di skrip yang diperiksa) dan tetap di sini sebagai logging.
#define RM_METHODS_LOG(X) \
	X(unloadAll) X(isExistMotion) X(findMotion) \
	X(requireLayerId) X(releaseLayerId) X(setResizable) \
	X(removeAllTextures) X(removeAllBg) X(removeAllCaption) \
	X(registerBg) X(registerCaption)
#define RM_METHODS_STATIC(X) X(setEmotePSBDecryptSeed) X(setEmotePSBDecryptFunc)
#define RM_METHODS_ALL(X) RM_METHODS_LOG(X) RM_METHODS_STATIC(X)

// Anggota D3DAdaptor / SeparateLayerAdaptor (jalur D3D tidak aktif karena getD3DAvailable()==0; ini hanya agar sentuhan
// ke adaptor tidak melempar). Properti disimpan apa adanya.
#define D3D_METHODS(X) X(doAlphaMaskOperation) X(setClearColor) X(captureCanvas) X(unloadUnusedTextures)
#define D3D_PROPS(X) X(canvasCaptureEnabled) X(clearEnabled)

// ---------------------------------------------------------------- pembangkit callback (logging)
#define DEF_PLAYER_M(name) \
	static tjs_error TJS_INTF_METHOD pm_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) { \
		logCall("Motion.Player." #name, n, p); return TJS_S_OK; }
PLAYER_METHODS_LOG(DEF_PLAYER_M)

#define DEF_PLAYER_P(name) \
	static tjs_error TJS_INTF_METHOD pg_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) { \
		logCall("Motion.Player." #name, 0, p, "get"); \
		if (s && r) { auto it = s->props.find(#name); if (it != s->props.end()) *r = it->second; } \
		return TJS_S_OK; } \
	static tjs_error TJS_INTF_METHOD ps_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) { \
		if (n < 1) return TJS_E_BADPARAMCOUNT; \
		logCall("Motion.Player." #name, 1, p, "set"); \
		{ if (s) s->props[#name] = *p[0]; } return TJS_S_OK; }
PLAYER_PROPS_LOG(DEF_PLAYER_P)

// [k2-S20] Motion.Player.variableKeys: game (affinesourcemotion.tjs: getOptions/_getOptions, dipanggil kagenvimage.onStore
// pada tag [ev]) membaca properti ini lalu memakai `.count` dan `[i]` -> HARUS Array, bukan void
// (log: "Cannot convert the variable type ((void) to Object)" di custom.ks:117). Daftar nama variabel motion belum
// diekstrak dari PSB, jadi mengembalikan Array kosong; getVariable(key) tidak dipanggil untuk Array kosong.
static tjs_error TJS_INTF_METHOD pg_variableKeys(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	logCall("Motion.Player.variableKeys", 0, p, "get");
	if (r) {
		std::map<std::string, tTJSVariant>::iterator it;
		if (s && (it = s->props.find("variableKeys")) != s->props.end() && it->second.Type() == tvtObject) *r = it->second;
		else { iTJSDispatch2 *a = TJSCreateArrayObject(); *r = tTJSVariant(a, a); a->Release(); }
	}
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD ps_variableKeys(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	if (n < 1) return TJS_E_BADPARAMCOUNT;
	logCall("Motion.Player.variableKeys", 1, p, "set");
	if (s) s->props["variableKeys"] = *p[0];
	return TJS_S_OK;
}

// Motion.EmotePlayer: semua logging.
#define DEF_EMOTE_M(name) \
	static tjs_error TJS_INTF_METHOD em_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionEmotePlayerStub *s) { \
		logCall("Motion.EmotePlayer." #name, n, p); return TJS_S_OK; }
PLAYER_METHODS(DEF_EMOTE_M)

#define DEF_EMOTE_P(name) \
	static tjs_error TJS_INTF_METHOD eg_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionEmotePlayerStub *s) { \
		logCall("Motion.EmotePlayer." #name, 0, p, "get"); \
		if (s && r) { auto it = s->props.find(#name); if (it != s->props.end()) *r = it->second; } \
		return TJS_S_OK; } \
	static tjs_error TJS_INTF_METHOD es_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionEmotePlayerStub *s) { \
		if (n < 1) return TJS_E_BADPARAMCOUNT; \
		logCall("Motion.EmotePlayer." #name, 1, p, "set"); \
		{ if (s) s->props[#name] = *p[0]; } return TJS_S_OK; }
PLAYER_PROPS(DEF_EMOTE_P)

#define DEF_RM_M(name) \
	static tjs_error TJS_INTF_METHOD rm_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionResourceManagerStub *s) { \
		logCall("Motion.ResourceManager." #name, n, p); return TJS_S_OK; }
RM_METHODS_ALL(DEF_RM_M)

#define DEF_D3D_M(name) \
	static tjs_error TJS_INTF_METHOD d3d_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionD3DAdaptorStub *s) { \
		logCall("Motion.D3DAdaptor." #name, n, p); return TJS_S_OK; } \
	static tjs_error TJS_INTF_METHOD sl_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionSeparateLayerAdaptorStub *s) { \
		logCall("Motion.SeparateLayerAdaptor." #name, n, p); return TJS_S_OK; }
D3D_METHODS(DEF_D3D_M)

#define DEF_D3D_P(name) \
	static tjs_error TJS_INTF_METHOD d3dg_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionD3DAdaptorStub *s) { \
		if (s && r) { auto it = s->props.find(#name); if (it != s->props.end()) *r = it->second; } return TJS_S_OK; } \
	static tjs_error TJS_INTF_METHOD d3ds_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionD3DAdaptorStub *s) { \
		if (n < 1) return TJS_E_BADPARAMCOUNT; \
		logCall("Motion.D3DAdaptor." #name, 1, p, "set"); \
		{ if (s) s->props[#name] = *p[0]; } return TJS_S_OK; } \
	static tjs_error TJS_INTF_METHOD slg_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionSeparateLayerAdaptorStub *s) { \
		if (s && r) { auto it = s->props.find(#name); if (it != s->props.end()) *r = it->second; } return TJS_S_OK; } \
	static tjs_error TJS_INTF_METHOD sls_##name(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionSeparateLayerAdaptorStub *s) { \
		if (n < 1) return TJS_E_BADPARAMCOUNT; \
		logCall("Motion.SeparateLayerAdaptor." #name, 1, p, "set"); \
		{ if (s) s->props[#name] = *p[0]; } return TJS_S_OK; }
D3D_PROPS(DEF_D3D_P)

// getD3DAvailable: kembalikan false supaya game memilih jalur non-D3D.
static tjs_error TJS_INTF_METHOD d3d_getD3DAvailable(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionD3DAdaptorStub *s) {
	logCall("Motion.D3DAdaptor.getD3DAvailable", n, p);
	if (r) *r = (tjs_int)0;
	return TJS_S_OK;
}

// ================================================================ ResourceManager NYATA
static tjs_error TJS_INTF_METHOD rm_load(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionResourceManagerStub *s) {
	if (n < 1) return TJS_E_BADPARAMCOUNT;
	ttstr path(*p[0]);
	std::string key = toUtf8(path);
	std::shared_ptr<motion::Scene> sc;
	std::map<std::string, std::shared_ptr<motion::Scene> >::iterator it = g_scenes.find(key);
	bool isMotion = true;
	if (it != g_scenes.end()) {
		sc = it->second;
	} else {
		double t0 = msNow();
		tTJSBinaryStream *st = TVPCreateStream(path, TJS_BS_READ);   // melempar bila berkas tidak ada: ditangkap game (loadResource)
		std::vector<uint8_t> buf;
		try {
			tjs_uint64 sz = st->GetSize();
			buf.resize((size_t)sz);
			if (sz) st->ReadBuffer(&buf[0], (tjs_uint)sz);
		} catch (...) { delete st; throw; }
		delete st;
		double t1 = msNow();
		sc.reset(new motion::Scene());
		sc->path = key;
		if (!sc->file.load(buf.empty() ? nullptr : &buf[0], buf.size()))
			TVPThrowExceptionMessage((ttstr(TJS_W("Motion::ResourceManager: bukan berkas PSB yang valid: ")) + path).c_str());
		isMotion = sc->init();
		char tmp[200];
		snprintf(tmp, sizeof tmp, "ResourceManager.load: %zu byte baca %.0f ms, parse %.0f ms, %s, canvas %dx%d, %zu ikon, label '%s'",
			buf.size(), t1 - t0, msNow() - t1, isMotion ? "motion" : "bukan-motion (emote?)", sc->W, sc->H, sc->icons.size(), sc->defaultChara().c_str());
		logMsg(std::string(tmp) + " : " + key);
		if (isMotion) { g_scenes[key] = sc; g_lastScene = sc; }
	}
	if (r) {
		iTJSDispatch2 *d = TJSCreateDictionaryObject();
		tTJSVariant v(path); d->PropSet(TJS_MEMBERENSURE, TJS_W("path"), NULL, &v, d);
		const psb::Value *md = sc->file.root.get("metadata");
		tTJSVariant mv = md ? psbToVariant(*md, 0) : tTJSVariant();
		d->PropSet(TJS_MEMBERENSURE, TJS_W("metadata"), NULL, &mv, d);
		tTJSVariant bv((tjs_int)(isMotion ? 1 : 0)); d->PropSet(TJS_MEMBERENSURE, TJS_W("isMotion"), NULL, &bv, d);
		*r = tTJSVariant(d, d); d->Release();
	}
	return TJS_S_OK;
}

static tjs_error TJS_INTF_METHOD rm_unload(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionResourceManagerStub *s) {
	logCall("Motion.ResourceManager.unload", n, p);
	if (n < 1) return TJS_S_OK;
	std::string key = toUtf8(ttstr(*p[0]));
	std::map<std::string, std::shared_ptr<motion::Scene> >::iterator it = g_scenes.find(key);
	if (it != g_scenes.end()) {
		if (g_lastScene == it->second) g_lastScene.reset();
		g_scenes.erase(it);   // Player yang masih memutar memegang shared_ptr sendiri
		if (!g_lastScene && !g_scenes.empty()) g_lastScene = g_scenes.rbegin()->second;
	}
	return TJS_S_OK;
}

// clearCache: buang tekstur terdekode (didekode ulang bila dibutuhkan); resource tetap termuat.
static tjs_error TJS_INTF_METHOD rm_clearCache(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionResourceManagerStub *s) {
	logCall("Motion.ResourceManager.clearCache", n, p);
	for (std::map<std::string, std::shared_ptr<motion::Scene> >::iterator it = g_scenes.begin(); it != g_scenes.end(); ++it) {
		motion::Scene &sc = *it->second;
		for (std::map<std::string, motion::Icon>::iterator ic = sc.icons.begin(); ic != sc.icons.end(); ++ic)
			if (ic->second.ready) { std::vector<uint8_t>().swap(ic->second.pm); ic->second.ready = false; }
		sc.decodedBytes = 0;
	}
	return TJS_S_OK;
}

// ================================================================ Player NYATA
static tjs_error TJS_INTF_METHOD pr_play(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	logCall("Motion.Player.play", n, p);
	if (n < 1 || !s) return TJS_E_BADPARAMCOUNT;
	std::string label = toUtf8(ttstr(*p[0]));
	int flags = n >= 2 ? (int)(tjs_int64)*p[1] : 1;
	std::shared_ptr<motion::Scene> sc = sceneForChara(s->chara);
	if (!sc) sc = g_lastScene;
	if (!sc) { logMsg("play('" + label + "'): belum ada resource yang di-load"); return TJS_S_OK; }
	if (!(flags & 1) && s->pb.active && s->pb.label == label && s->pb.scene == sc) return TJS_S_OK;   // bukan Force & sudah berjalan
	if (!s->pb.select(sc, s->chara, label)) {
		std::string have; std::vector<std::string> ls = sc->motionLabels(s->chara.empty() ? sc->defaultChara() : s->chara);
		for (size_t i = 0; i < ls.size() && i < 8; i++) have += (i ? "," : "") + ls[i];
		logMsg("play: motion tidak ditemukan: chara='" + s->chara + "' label='" + label + "' (label di chara: " + have + ")");
		s->pb.active = false;
		return TJS_S_OK;
	}
	s->lastKey.valid = false; s->cacheValid = false;
	s->draws = 0;
	char tmp[200]; snprintf(tmp, sizeof tmp, "play: chara='%s' lastTime=%g loopTime=%g flags=%d", s->pb.chara.c_str(), s->pb.lastTime, s->pb.loopTime, flags);
	logMsg(std::string(tmp) + " label='" + label + "'");
	return TJS_S_OK;
}

static tjs_error TJS_INTF_METHOD pr_stop(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	logCall("Motion.Player.stop", n, p);
	if (s) { s->pb.active = false; s->lastKey.valid = false; s->cacheValid = false; std::vector<uint8_t>().swap(s->cache); s->frameValid = false; std::vector<uint8_t>().swap(s->frame); }
	return TJS_S_OK;
}

// skip / skipToSync: tanpa loop -> lompat ke akhir (frame terakhir ditahan, playing=false). Dengan loop: tidak melakukan apa-apa.
static tjs_error TJS_INTF_METHOD pr_skip(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	logCall("Motion.Player.skip", n, p);
	if (s && s->pb.active && s->pb.loopTime < 0) { s->pb.t = s->pb.lastTime; s->pb.finished = true; }
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD pr_skipToSync(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	logCall("Motion.Player.skipToSync", n, p);
	if (s && s->pb.active && s->pb.loopTime < 0) { s->pb.t = s->pb.lastTime; s->pb.finished = true; }
	return TJS_S_OK;
}

// [k2-S30] Variabel motion (mis. "language"): menentukan frame pada motion berparameter.
static tjs_error TJS_INTF_METHOD pr_setVariable(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	logCall("Motion.Player.setVariable", n, p);
	if (n < 2 || !s) return TJS_S_OK;
	if (p[1]->Type() != tvtInteger && p[1]->Type() != tvtReal) return TJS_S_OK;
	s->pb.vars[toUtf8(ttstr(*p[0]))] = (double)*p[1];
	s->lastKey.valid = false; s->cacheValid = false; s->frameValid = false;
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD pr_getVariable(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	logCall("Motion.Player.getVariable", n, p);
	if (r && s && n >= 1) {
		auto it = s->pb.vars.find(toUtf8(ttstr(*p[0])));
		*r = (tjs_real)(it != s->pb.vars.end() ? it->second : 0);
	}
	return TJS_S_OK;
}

// progress(ms): game menyatakan waktu dalam milidetik; berkas dalam frame 60 fps (ms*60/1000: terverifikasi dari _playTimeline).
static tjs_error TJS_INTF_METHOD pr_progress(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	logCall("Motion.Player.progress", n, p);
	if (!s || n < 1) return TJS_S_OK;
	double ms = (double)*p[0];
	double speed = 1.0;
	std::map<std::string, tTJSVariant>::iterator it = s->props.find("speed");
	if (it != s->props.end() && (it->second.Type() == tvtInteger || it->second.Type() == tvtReal)) speed = (double)it->second;
	s->pb.advance(ms * 60.0 / 1000.0 * speed);
	return TJS_S_OK;
}

// setDrawAffineTranslateMatrix(m11, m21, m12, m22, m14, m24): x' = m11*x + m12*y + m14 ; y' = m21*x + m22*y + m24
static tjs_error TJS_INTF_METHOD pr_setDrawAffineTranslateMatrix(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	logCall("Motion.Player.setDrawAffineTranslateMatrix", n, p);
	if (!s || n < 6) return TJS_E_BADPARAMCOUNT;
	double m11 = (double)*p[0], m21 = (double)*p[1], m12 = (double)*p[2], m22 = (double)*p[3], m14 = (double)*p[4], m24 = (double)*p[5];
	s->mat[0] = m11; s->mat[1] = m12; s->mat[2] = m14; s->mat[3] = m21; s->mat[4] = m22; s->mat[5] = m24;
	s->matSet = true;
	return TJS_S_OK;
}

static bool sameKey(const MotionPlayerStub::Key &a, const MotionPlayerStub::Key &b) {
	if (!a.valid || !b.valid || a.sc != b.sc || a.label != b.label || a.t != b.t || a.w != b.w || a.h != b.h) return false;
	for (int i = 0; i < 6; i++) if (a.m[i] != b.m[i]) return false;
	return true;
}

static tjs_error TJS_INTF_METHOD pr_draw(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	if (!s || n < 1) return TJS_E_BADPARAMCOUNT;
	if (!s->pb.active || !s->pb.scene) return TJS_S_OK;   // belum ada motion: tidak menggambar apa pun
	k2perf::Scope k2m_(k2perf::MOTION);   // [k2-S66]
	int c;
	bool doLog = shouldLog("Motion.Player.draw", c);
	LayerBuf lb;
	iTJSDispatch2 *target = p[0]->Type() == tvtObject ? p[0]->AsObjectNoAddRef() : nullptr;
	int lw = 0, lh = 0;
	tTJSNI_BaseLayer *native = layerForUpload(target, lw, lh);
	if (!native) {
		if (doLog) logMsg("draw: argumen bukan Layer yang valid / buffer tidak tersedia");
		return TJS_S_OK;
	}
	double t0 = msNow();
	static double lastEnd = 0;   // [k2-S26] diagnosis: waktu di luar draw (skrip, komposisi layer, tampil)
	const double gap = lastEnd > 0 ? t0 - lastEnd : 0;
	motion::Scene &sc = *s->pb.scene;
	// [k2-S20] Matriks akhir. ASUMSI 1 (S19: M(game) * Translate(W/2, H/2)) SALAH untuk game: matriks yang dikirim game lewat
	// setDrawAffineTranslateMatrix SUDAH memuat translasi ke tengah (log: layer 1920x1080 -> (1 0 960 | 0 1 540)); menambah W/2,H/2 lagi
	// menggeser gambar +(960,540) ke kanan-bawah. Maka bila game memanggil setDrawAffineTranslateMatrix, matriks itu dipakai APA ADANYA;
	// hanya bila tidak pernah di-set dipakai default Translate(W/2, H/2) (titik asal koordinat motion = tengah kanvas).
	double cx = sc.W / 2.0, cy = sc.H / 2.0;
	double m11 = s->mat[0], m12 = s->mat[1], m14 = s->mat[2], m21 = s->mat[3], m22 = s->mat[4], m24 = s->mat[5];
	motion::Mat root = { { 1, 0, cx }, { 0, 1, cy } };
	if (s->matSet) { root[0][0] = m11; root[0][1] = m12; root[0][2] = m14; root[1][0] = m21; root[1][1] = m22; root[1][2] = m24; }

	MotionPlayerStub::Key key;
	key.sc = &sc; key.label = s->pb.label; key.t = s->pb.evalTime(); key.w = lw; key.h = lh; key.valid = true;
	key.m[0] = root[0][0]; key.m[1] = root[0][1]; key.m[2] = root[0][2]; key.m[3] = root[1][0]; key.m[4] = root[1][1]; key.m[5] = root[1][2];

	size_t st[3] = { 0, 0, 0 }; std::string err; bool cached = false;
	bool direct = false;
	if (motion::playbackCoversAll(s->pb, root, lw, lh)) {
		if (!s->frameValid || !sameKey(key, s->frameKey)) {
			s->frame.resize((size_t)lw * lh * 4);
			motion::renderPlayback(s->pb, root, &s->frame[0], lw, lh, (ptrdiff_t)lw * 4, st, &err);
			s->frameKey = key; s->frameValid = true;
		} else cached = true;
		direct = uploadFrame(native, &s->frame[0], lw, lh);
	}
	if (!direct && !getLayerBuf(target, lb)) {
		if (doLog) logMsg("draw: buffer Layer tidak tersedia");
		return TJS_S_OK;
	}
	if (direct) {
		s->lastKey.valid = false; s->cacheValid = false;
	} else if (sameKey(key, s->lastKey)) {
		// gambar yang sama diminta lagi (mis. progress(0) lalu draw): dirender sekali ke buffer transparan, selanjutnya hanya di-composite
		if (!s->cacheValid) {
			s->cache.assign((size_t)lb.w * lb.h * 4, 0);
			motion::renderPlayback(s->pb, root, &s->cache[0], lb.w, lb.h, (ptrdiff_t)lb.w * 4, st, &err);
			s->cacheValid = true;
		}
		for (int y = 0; y < lb.h; y++) {
			const uint8_t *src = &s->cache[(size_t)y * lb.w * 4]; uint8_t *dst = lb.buf + (ptrdiff_t)y * lb.pitch;
			for (int x = 0; x < lb.w; x++, src += 4, dst += 4)
				if (src[3]) motion::compositePixel(dst, src[0], src[1], src[2], src[3]);
		}
		cached = true;
	} else {
		s->lastKey = key; s->cacheValid = false;
		motion::renderPlayback(s->pb, root, lb.buf, lb.w, lb.h, lb.pitch, st, &err);
	}
	lastEnd = msNow();
	double ms = lastEnd - t0;
	if (!err.empty()) logMsg("draw: ikon gagal: " + err);
	static int slow = 0;
	s->draws++;
	if (doLog || (ms > 150 && slow++ < 10) || (s->draws % 30) == 1) {
		char tmp[320];
		snprintf(tmp, sizeof tmp, "draw: layer %dx%d t=%.2f matriks%s=[%.3g %.3g %.3g | %.3g %.3g %.3g] perintah=%zu gagal=%zu piksel=%zu %.1f ms%s jeda=%.1f ms%s draw#%u",
			lw, lh, key.t, s->matSet ? "(game)" : "(identitas)", s->mat[0], s->mat[1], s->mat[2], s->mat[3], s->mat[4], s->mat[5], st[0], st[1], st[2], ms, cached ? " [cache]" : "", gap, direct ? " [unggah]" : " [baca-tulis]", s->draws);
		logMsg(tmp);
	}
	return TJS_S_OK;
}

// Properti nyata Player.
static tjs_error TJS_INTF_METHOD pg_motion(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	if (r) *r = (s && s->pb.active) ? utf8ToTtstr(s->pb.label) : ttstr(TJS_W(""));
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD ps_motion(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	logCall("Motion.Player.motion", n, p, "set(diabaikan)");
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD pg_playing(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	if (r) *r = (tjs_int)((s && s->pb.active && !s->pb.finished) ? 1 : 0);
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD pg_animating(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {   // ASUMSI 4: == playing
	if (r) *r = (tjs_int)((s && s->pb.active && !s->pb.finished) ? 1 : 0);
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD pg_loopTime(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	if (r) *r = (s && s->pb.active) ? (tjs_real)s->pb.loopTime : (tjs_real)-1;
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD pg_chara(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	if (r) *r = s ? utf8ToTtstr(s->chara) : ttstr(TJS_W(""));
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD ps_chara(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) {
	logCall("Motion.Player.chara", n, p, "set");
	if (s && n >= 1) s->chara = toUtf8(ttstr(*p[0]));
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD ps_readonly(tTJSVariant *r, tjs_int n, tTJSVariant **p, MotionPlayerStub *s) { return TJS_S_OK; }

// ---------------------------------------------------------------- factory (log argumen konstruktor)
#define DEF_FACTORY(Cls, label) \
	static tjs_error TJS_INTF_METHOD factory_##Cls(Cls **result, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) { \
		logCall(label ".<new>", n, p); *result = new Cls(); return TJS_S_OK; }
DEF_FACTORY(MotionPlayerStub,              "Motion.Player")
DEF_FACTORY(MotionEmotePlayerStub,         "Motion.EmotePlayer")
DEF_FACTORY(MotionD3DAdaptorStub,          "Motion.D3DAdaptor")
DEF_FACTORY(MotionSeparateLayerAdaptorStub,"Motion.SeparateLayerAdaptor")

static tjs_error TJS_INTF_METHOD factory_MotionResourceManagerStub(MotionResourceManagerStub **result, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	logCall("Motion.ResourceManager.<new>", n, p);
	*result = new MotionResourceManagerStub();
	if (n >= 2 && (p[1]->Type() == tvtInteger || p[1]->Type() == tvtReal)) (*result)->cacheSize = (double)*p[1];
	return TJS_S_OK;
}

// ---------------------------------------------------------------- registrasi
#define REG_PLAYER_M(name) NCB_METHOD_RAW_CALLBACK(name, &pm_##name, 0);
#define REG_PLAYER_P(name) NCB_PROPERTY_RAW_CALLBACK(name, &pg_##name, &ps_##name, 0);
#define REG_PLAYER_REAL(name) NCB_METHOD_RAW_CALLBACK(name, &pr_##name, 0);
#define REG_D3D_M(name) NCB_METHOD_RAW_CALLBACK(name, &d3d_##name, 0);
#define REG_D3D_P(name) NCB_PROPERTY_RAW_CALLBACK(name, &d3dg_##name, &d3ds_##name, 0);
#define REG_SL_M(name)  NCB_METHOD_RAW_CALLBACK(name, &sl_##name, 0);
#define REG_SL_P(name)  NCB_PROPERTY_RAW_CALLBACK(name, &slg_##name, &sls_##name, 0);
#define REG_RM_STATIC(name) NCB_METHOD_RAW_CALLBACK(name, &rm_##name, TJS_STATICMEMBER);
#define REG_RM_INST(name)   NCB_METHOD_RAW_CALLBACK(name, &rm_##name, 0);

// Konstanta: NILAI PLACEHOLDER (belum diverifikasi), kecuali PlayFlagForce = 1 (dipakai sebagai bit di play()).
// Didaftarkan di Motion dan Motion.Player.
#define CONSTS_SEQ(X) \
	X(LayerTypeObj,0) X(LayerTypeShape,1) X(LayerTypeLayout,2) X(LayerTypeMotion,3) \
	X(LayerTypeParticle,4) X(LayerTypeCamera,5) \
	X(ShapeTypePoint,0) X(ShapeTypeCircle,1) X(ShapeTypeRect,2) X(ShapeTypeQuad,3) \
	X(PlayFlagForce,1) X(PlayFlagChain,2) X(PlayFlagAsCan,4) X(PlayFlagJoin,8) X(PlayFlagStealth,16) \
	X(TransformOrderFlip,0) X(TransformOrderSlant,1) X(TransformOrderZoom,2) X(TransformOrderAngle,3) \
	X(CoordinateRecutangularXY,0) X(CoordinateRecutangularXZ,1) \
	X(MaskModeAlpha,1)
#define REG_CONST(name, val) Variant(TJS_W(#name), (tjs_int)(val));

NCB_REGISTER_SUBCLASS(MotionPlayerStub) {
	Factory(&factory_MotionPlayerStub);
	PLAYER_METHODS_LOG(REG_PLAYER_M)
	PLAYER_METHODS_REAL(REG_PLAYER_REAL)
	PLAYER_PROPS_LOG(REG_PLAYER_P)
	NCB_PROPERTY_RAW_CALLBACK(variableKeys, &pg_variableKeys, &ps_variableKeys, 0);
	NCB_PROPERTY_RAW_CALLBACK(motion,    &pg_motion,    &ps_motion,    0);
	NCB_PROPERTY_RAW_CALLBACK(playing,   &pg_playing,   &ps_readonly,  0);
	// [k2-S28] AffineSourceMotion.isFlip() membaca allplaying: tanpa ini motion layar (judul/logo game) berhenti di frame 0.
	NCB_PROPERTY_RAW_CALLBACK(allplaying, &pg_playing,   &ps_readonly,  0);
	NCB_PROPERTY_RAW_CALLBACK(animating, &pg_animating, &ps_readonly,  0);
	NCB_PROPERTY_RAW_CALLBACK(loopTime,  &pg_loopTime,  &ps_readonly,  0);
	NCB_PROPERTY_RAW_CALLBACK(chara,     &pg_chara,     &ps_chara,     0);
	CONSTS_SEQ(REG_CONST)
}

#define REG_EMOTE_M(name) NCB_METHOD_RAW_CALLBACK(name, &em_##name, 0);
#define REG_EMOTE_P(name) NCB_PROPERTY_RAW_CALLBACK(name, &eg_##name, &es_##name, 0);
NCB_REGISTER_SUBCLASS(MotionEmotePlayerStub) {
	Factory(&factory_MotionEmotePlayerStub);
	PLAYER_METHODS(REG_EMOTE_M)
	PLAYER_PROPS(REG_EMOTE_P)
	CONSTS_SEQ(REG_CONST)
}

NCB_REGISTER_SUBCLASS(MotionResourceManagerStub) {
	Factory(&factory_MotionResourceManagerStub);
	RM_METHODS_STATIC(REG_RM_STATIC)
	RM_METHODS_LOG(REG_RM_INST)
	NCB_METHOD_RAW_CALLBACK(load,       &rm_load,       0);
	NCB_METHOD_RAW_CALLBACK(unload,     &rm_unload,     0);
	NCB_METHOD_RAW_CALLBACK(clearCache, &rm_clearCache, 0);
}

NCB_REGISTER_SUBCLASS(MotionD3DAdaptorStub) {
	Factory(&factory_MotionD3DAdaptorStub);
	D3D_METHODS(REG_D3D_M)
	D3D_PROPS(REG_D3D_P)
	NCB_METHOD_RAW_CALLBACK(getD3DAvailable,      &d3d_getD3DAvailable,      TJS_STATICMEMBER);
}

NCB_REGISTER_SUBCLASS(MotionSeparateLayerAdaptorStub) {
	Factory(&factory_MotionSeparateLayerAdaptorStub);
	D3D_METHODS(REG_SL_M)
	D3D_PROPS(REG_SL_P)
}

NCB_REGISTER_CLASS_DIFFER(Motion, MotionStub) {
	NCB_SUBCLASS(Player,               MotionPlayerStub);
	NCB_SUBCLASS(EmotePlayer,          MotionEmotePlayerStub);
	NCB_SUBCLASS(ResourceManager,      MotionResourceManagerStub);
	NCB_SUBCLASS(D3DAdaptor,           MotionD3DAdaptorStub);
	NCB_SUBCLASS(SeparateLayerAdaptor, MotionSeparateLayerAdaptorStub);
	CONSTS_SEQ(REG_CONST)
}
