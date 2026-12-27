// [k2-S51] AlphaMovie.dll : kelas global AlphaMovie untuk efek .amv (dipakai gfx_amovie.tjs).
//   open(storage) / play() / stop() / showNextImage(layer) -> nomor frame yang ditampilkan
//   (jumlah frame bila sudah habis dan loop=false; -1 bila tidak ada berkas)
//   frame, loop, numOfFrame, FPSRate, FPSScale, screenWidth, screenHeight
#include "k2perf.h"   // [k2-S62]
#include "ncbind/ncbind.hpp"
#include "StorageIntf.h"
#include "BinaryStream.h"
#include "DebugIntf.h"
#include "amv/AMVPlayer.h"
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#define NCB_MODULE_NAME TJS_W("AlphaMovie.dll")

namespace {

struct AlphaMovieNative {
	std::unique_ptr<tTJSBinaryStream> stream;   // frame dibaca saat dipakai: ada berkas >140 MB
	std::vector<std::pair<tjs_uint64, uint32_t> > index;
	amv::Player player;   // [k2-S55] mengurai frame berikutnya di latar
	amv::Decoder &decoder = player.decoder;
	ttstr name;
	tjs_int cur = 0;
	bool loop = false, playing = false;
	int logged = 0;

	void close() { player.reset(); stream.reset(); index.clear(); cur = 0; }
	void open(const ttstr &storage) {
		close(); name = storage; logged = 0;
		ttstr placed = TVPGetPlacedPath(storage);
		stream.reset(TVPCreateStream(placed.IsEmpty() ? storage : placed, TJS_BS_READ));
		uint8_t head[amv::HEADER_MAX];
		const tjs_uint got = stream->Read(head, sizeof(head));
		if (!decoder.init(head, got)) {
			close();
			TVPThrowExceptionMessage((ttstr(TJS_W("AlphaMovie: bukan berkas AMV yang didukung: ")) + storage).c_str());
		}
		const tjs_uint64 total = stream->GetSize();
		for (tjs_uint64 at = (tjs_uint64)decoder.header.size; at + 8 <= total;) {
			uint8_t h[8];
			stream->Seek((tjs_int64)at, TJS_BS_SEEK_SET);
			if (stream->Read(h, 8) != 8 || memcmp(h, "FRAM", 4)) break;
			uint32_t size = amv::u32(h + 4);
			if (size > total - at - 8 || size > (64u << 20)) break;
			index.push_back(std::make_pair(at + 8, size));
			at += 8 + (tjs_uint64)size;
		}
		TVPAddLog(ttstr(TJS_W("[amv] buka ")) + storage + TJS_W(" frame=") + ttstr((tjs_int)index.size()) + TJS_W(" tipe=") + ttstr((tjs_int)decoder.header.type));
	}
	bool read(int n, std::vector<uint8_t> &out) {
		out.resize(index[n].second);
		stream->Seek((tjs_int64)index[n].first, TJS_BS_SEEK_SET);
		return stream->Read(out.data(), (tjs_uint)out.size()) == out.size();
	}
};

static tTJSVariant getProp(iTJSDispatch2 *o, const tjs_char *n) {
	tTJSVariant v;
	if (TJS_FAILED(o->PropGet(0, n, NULL, &v, o))) TVPThrowExceptionMessage(TJS_W("AlphaMovie: objek Layer diperlukan"));
	return v;
}
static void setProp(iTJSDispatch2 *o, const tjs_char *n, tjs_int value) {
	tTJSVariant v(value); o->PropSet(0, n, NULL, &v, o);
}
static void call(iTJSDispatch2 *o, const tjs_char *n, tjs_int a, tjs_int b) {
	tTJSVariant va(a), vb(b); tTJSVariant *p[2] = { &va, &vb };
	o->FuncCall(0, n, NULL, NULL, 2, p, o);
}

static tjs_error TJS_INTF_METHOD factory_AlphaMovie(AlphaMovieNative **result, tjs_int, tTJSVariant **, iTJSDispatch2 *) {
	*result = new AlphaMovieNative();
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD am_open(tTJSVariant *, tjs_int n, tTJSVariant **p, AlphaMovieNative *s) {
	if (n < 1) return TJS_E_BADPARAMCOUNT;
	s->open(ttstr(*p[0]));
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD am_play(tTJSVariant *, tjs_int, tTJSVariant **, AlphaMovieNative *s) { s->playing = true; return TJS_S_OK; }
static tjs_error TJS_INTF_METHOD am_stop(tTJSVariant *, tjs_int, tTJSVariant **, AlphaMovieNative *s) { s->playing = false; return TJS_S_OK; }

static tjs_error TJS_INTF_METHOD am_showNextImage(tTJSVariant *r, tjs_int n, tTJSVariant **p, AlphaMovieNative *s) {
	if (n < 1) return TJS_E_BADPARAMCOUNT;
	const tjs_int count = (tjs_int)s->index.size();
	if (r) *r = (tjs_int)-1;
	if (!s->stream || !count) return TJS_S_OK;
	if (s->cur >= count) {
		if (!s->loop) { if (r) *r = count; return TJS_S_OK; }
		s->cur %= count;
	}
	if (p[0]->Type() != tvtObject || !p[0]->AsObjectNoAddRef()) return TJS_E_INVALIDPARAM;
	iTJSDispatch2 *layer = p[0]->AsObjectNoAddRef();
	k2perf::Scope k2a_(k2perf::AMVFRAME);   // [k2-S62]
	auto t0 = std::chrono::steady_clock::now();
	const int shown = s->player.show((int)s->cur, (int)count, s->loop, [s](int i, std::vector<uint8_t> &out) { return s->read(i, out); });
	if (shown < 0) {
		TVPAddLog(ttstr(TJS_W("[amv] frame rusak di ")) + s->name);
		return TJS_S_OK;
	}
	const amv::Frame &f = s->player.frame();
	const int w = std::min(f.w, s->decoder.header.width - f.x), h = std::min(f.h, s->decoder.header.height - f.y);
	if (w <= 0 || h <= 0) return TJS_S_OK;
	call(layer, TJS_W("setImageSize"), w, h);
	call(layer, TJS_W("setSize"), w, h);
	setProp(layer, TJS_W("left"), f.x);
	setProp(layer, TJS_W("top"), f.y);
	uint8_t *dst = reinterpret_cast<uint8_t *>((intptr_t)getProp(layer, TJS_W("mainImageBufferForWrite")).AsInteger());
	const tjs_int pitch = (tjs_int)getProp(layer, TJS_W("mainImageBufferPitch")).AsInteger();
	if (!dst) return TJS_S_OK;
	for (int y = 0; y < h; y++) memcpy(dst + (ptrdiff_t)y * pitch, &f.rgba[(size_t)y * f.w * 4], (size_t)w * 4);
	layer->FuncCall(0, TJS_W("update"), NULL, NULL, 0, NULL, layer);
	if (s->logged < 3 || shown >= s->logged * 20) {   // beberapa frame awal, lalu sekali-sekali
		s->logged++;
		int ms = (int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
		TVPAddLog(ttstr(TJS_W("[amv] frame ")) + ttstr(shown) + (s->player.hit ? TJS_W(" siap ") : TJS_W(" urai ")) + ttstr(w) + TJS_W("x") + ttstr(h) + TJS_W(" ") + ttstr(ms) + TJS_W("ms"));
	}
	if (r) *r = (tjs_int)shown;
	s->cur = shown + 1;
	return TJS_S_OK;
}

#define K2_GET(name, expr) static tjs_error TJS_INTF_METHOD get_##name(tTJSVariant *r, tjs_int, tTJSVariant **, AlphaMovieNative *s) { if (r) *r = (tjs_int)(expr); return TJS_S_OK; }
#define K2_RO(name) static tjs_error TJS_INTF_METHOD set_##name(tTJSVariant *, tjs_int, tTJSVariant **, AlphaMovieNative *) { return TJS_E_ACCESSDENYED; }
K2_GET(frame, s->cur)
K2_GET(loop, s->loop)
K2_GET(numOfFrame, s->index.size())      K2_RO(numOfFrame)
K2_GET(FPSRate, s->stream ? s->decoder.header.rate : 30)     K2_RO(FPSRate)
K2_GET(FPSScale, s->stream ? s->decoder.header.scale : 1)    K2_RO(FPSScale)
K2_GET(screenWidth, s->stream ? s->decoder.header.width : 0)    K2_RO(screenWidth)
K2_GET(screenHeight, s->stream ? s->decoder.header.height : 0)  K2_RO(screenHeight)
static tjs_error TJS_INTF_METHOD set_frame(tTJSVariant *, tjs_int n, tTJSVariant **p, AlphaMovieNative *s) {
	if (n < 1) return TJS_E_BADPARAMCOUNT;
	s->cur = std::max<tjs_int>(0, (tjs_int)*p[0]); return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD set_loop(tTJSVariant *, tjs_int n, tTJSVariant **p, AlphaMovieNative *s) {
	if (n < 1) return TJS_E_BADPARAMCOUNT;
	s->loop = p[0]->operator bool(); return TJS_S_OK;
}

} // namespace

#define K2_PROP(name) NCB_PROPERTY_RAW_CALLBACK(name, &get_##name, &set_##name, 0)
NCB_REGISTER_CLASS_DIFFER(AlphaMovie, AlphaMovieNative) {
	Factory(&factory_AlphaMovie);
	NCB_METHOD_RAW_CALLBACK(open, &am_open, 0);
	NCB_METHOD_RAW_CALLBACK(play, &am_play, 0);
	NCB_METHOD_RAW_CALLBACK(stop, &am_stop, 0);
	NCB_METHOD_RAW_CALLBACK(showNextImage, &am_showNextImage, 0);
	K2_PROP(frame);
	K2_PROP(loop);
	K2_PROP(numOfFrame);
	K2_PROP(FPSRate);
	K2_PROP(FPSScale);
	K2_PROP(screenWidth);
	K2_PROP(screenHeight);
}
