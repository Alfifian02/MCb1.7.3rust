// LoadPBD.cpp -- pemuat gambar ".pbd" ("KBAD100"): menyusun layer-layer gambar statis menjadi satu bitmap.
// Dipakai game sebagai `altStorage` (cadangan statis) saat animasi motion (.mtn) tidak tersedia, mis. title_bg0_logo.pbd.
// Parser dan blending ada di PBDCore.h (diuji di host: tests/tjs_host/pbd_test.sh).
#include "tjsCommHead.h"
#include "GraphicsLoaderIntf.h"
#include "StorageIntf.h"
#include "UtilStreams.h"
#include "MsgIntf.h"
#include "DebugIntf.h"
#include "tjsDictionary.h"
#include "PBDCore.h"
#include <vector>

tTVPGraphicHandlerType* TVPFindGraphicLoadHandler(ttstr &_name, ttstr *maskname, ttstr *provincename);

namespace {

struct SubImage {
	tjs_uint w = 0, h = 0;
	tTVPGraphicPixelFormat fmt = gpfRGBA;
	std::vector<tjs_uint32> px;
};

int SubSizeCallback(void *cb, tjs_uint w, tjs_uint h, tTVPGraphicPixelFormat fmt) {
	SubImage *s = (SubImage*)cb;
	s->w = w; s->h = h; s->fmt = fmt;
	s->px.assign((size_t)w * h, 0);
	return (int)(w * 4);
}

void *SubScanLineCallback(void *cb, tjs_int y) {
	SubImage *s = (SubImage*)cb;
	if (y < 0 || (tjs_uint)y >= s->h) return nullptr;
	return &s->px[(size_t)y * s->w];
}

ttstr ToTtstr(const std::u16string &s) {
	std::vector<tjs_char> b(s.size() + 1);
	for (size_t k = 0; k < s.size(); k++) b[k] = (tjs_char)s[k];
	b[s.size()] = 0;
	return ttstr(&b[0]);
}

bool LoadSub(const ttstr &name, SubImage &out) {
	try {
		ttstr n = TVPNormalizeStorageName(name);
		ttstr mask;
		tTVPGraphicHandlerType *h = TVPFindGraphicLoadHandler(n, &mask, nullptr);
		if (!h) return false;
		tTVPStreamHolder holder(n);
		h->Load(h->FormatData, &out, SubSizeCallback, SubScanLineCallback, nullptr, holder.Get(), -1, glmNormal);
		if (out.fmt == gpfRGB || out.fmt == gpfLuminance)     // tanpa kanal alpha: buat buram
			for (size_t k = 0; k < out.px.size(); k++) out.px[k] |= 0xff000000u;
		return out.w > 0 && out.h > 0;
	} catch (...) {
		return false;
	}
}

bool ReadAll(tTJSBinaryStream *src, std::vector<tjs_uint8> &buf) {
	tjs_uint64 size = src->GetSize();
	if (size == 0 || size > (64u << 20)) return false;
	src->SetPosition(0);
	buf.resize((size_t)size);
	src->ReadBuffer(&buf[0], (tjs_uint)size);
	return true;
}

} // namespace

//---------------------------------------------------------------------------
void TVPLoadPBD(void *formatdata, void *callbackdata, tTVPGraphicSizeCallback sizecallback,
	tTVPGraphicScanLineCallback scanlinecallback, tTVPMetaInfoPushCallback metainfopushcallback,
	tTJSBinaryStream *src, tjs_int32 keyidx, tTVPGraphicLoadMode mode)
{
	if (mode != glmNormal) TVPThrowExceptionMessage(TJS_W("pbd: hanya mendukung mode normal"));
	std::vector<tjs_uint8> buf;
	if (!ReadAll(src, buf)) TVPThrowExceptionMessage(TJS_W("pbd: berkas kosong/terlalu besar"));

	int W = 0, H = 0; std::vector<pbd::Layer> layers; std::string err;
	if (!pbd::parse(&buf[0], buf.size(), W, H, layers, err))
		TVPThrowExceptionMessage((ttstr(TJS_W("pbd: ")) + ttstr(err.c_str())).c_str());

	std::vector<tjs_uint32> canvas((size_t)W * H, 0);
	// layer pertama = paling atas, jadi gambar dari yang terakhir (paling bawah) ke yang pertama
	for (size_t k = layers.size(); k-- > 0; ) {
		const pbd::Layer &L = layers[k];
		if (!L.visible) continue;
		SubImage img;
		ttstr nm = ToTtstr(L.file);
		if (!LoadSub(nm, img)) {
			TVPAddLog(TJS_W("pbd: layer tidak bisa dimuat, dilewati: ") + nm);
			continue;
		}
		pbd::blendOver(&canvas[0], W, H, &img.px[0], (int)img.w, (int)img.h, L.left, L.top, L.opacity);
	}

	sizecallback(callbackdata, (tjs_uint)W, (tjs_uint)H, gpfRGBA);
	for (int y = 0; y < H; y++) {
		void *line = scanlinecallback(callbackdata, y);
		if (!line) break;
		memcpy(line, &canvas[(size_t)y * W], (size_t)W * 4);
		scanlinecallback(callbackdata, -1);
	}
}

//---------------------------------------------------------------------------
void TVPLoadHeaderPBD(void *formatdata, tTJSBinaryStream *src, iTJSDispatch2 **dic)
{
	std::vector<tjs_uint8> buf;
	int W = 0, H = 0; std::vector<pbd::Layer> layers; std::string err;
	if (!ReadAll(src, buf) || !pbd::parse(&buf[0], buf.size(), W, H, layers, err))
		TVPThrowExceptionMessage(TJS_W("pbd: header tidak valid"));
	*dic = TJSCreateDictionaryObject();
	tTJSVariant vw((tjs_int)W), vh((tjs_int)H);
	(*dic)->PropSet(TJS_MEMBERENSURE, TJS_W("width"), NULL, &vw, *dic);
	(*dic)->PropSet(TJS_MEMBERENSURE, TJS_W("height"), NULL, &vh, *dic);
}
