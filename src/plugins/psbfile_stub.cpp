// psbfile_stub.cpp -- psbfile.dll : kelas global PSBFile (S20)
//
// Mengapa: StorageData (system/storagedata.tjs) memuat skenario game dari "<nama>.ks.scn" (PSB) lewat
//   if (typeof PSBFile != "Object") Plugins.link("psbfile.dll");   var data = new PSBFile(storage);   data.root.scenes ...
// tanpa kelas ini mulai permainan gagal: `Member "PSBFile" does not exist` di start.ks:21 (log 2026-12-21).
// Pemakai lain (dibongkar dari bytecode): psdlayer.loadPIMG -> `var p = new PSBFile(); p.load(storage) -> bool; p.root.layers[i] ...`
// dan uiextra.tjs (hanya Plugins.link).
//
// API yang diimplementasikan (hanya yang terlihat dipakai game):
//   new PSBFile([storage])  : bila storage diberikan, dimuat; gagal -> exception
//   load(storage)           : true/false (tidak melempar)
//   root                    : pohon lengkap sebagai Dictionary/Array/String/int/real/Octet (lihat motion/PsbToTjs.h); di-cache
// Membungkus "mdf\0" (zlib) bila ada. BELUM ADA: PSBValue / akses malas / penulisan.
// ASUMSI yang perlu bukti dari log perangkat: struktur `root.scenes[i].label/jumplabels/...` persis seperti yang diharapkan
// storagedata.tjs (pohon PSB dikonversi apa adanya, tanpa penamaan ulang).
#include "ncbind/ncbind.hpp"
#include "StorageIntf.h"
#include "BinaryStream.h"
#include "tjsArray.h"
#include "motion/PsbToTjs.h"
#include <zlib.h>
#include <string>
#include <vector>

#define NCB_MODULE_NAME TJS_W("psbfile.dll")

namespace {

struct PSBFileNative {
	psb::File file;
	bool loaded;
	bool haveRoot;
	tTJSVariant rootVar;
	PSBFileNative() : loaded(false), haveRoot(false) {}

	// false bila berkas tidak ada / bukan PSB; err berisi alasan
	bool loadStorage(const ttstr &path, std::string &err) {
		loaded = false; haveRoot = false; rootVar.Clear();
		std::vector<uint8_t> buf;
		try {
			tTJSBinaryStream *st = TVPCreateStream(path, TJS_BS_READ);
			try {
				tjs_uint64 sz = st->GetSize();
				buf.resize((size_t)sz);
				if (sz) st->ReadBuffer(&buf[0], (tjs_uint)sz);
			} catch (...) { delete st; throw; }
			delete st;
		} catch (...) { err = "tidak bisa membaca berkas"; return false; }
		if (buf.size() >= 8 && buf[0] == 'm' && buf[1] == 'd' && buf[2] == 'f' && buf[3] == 0) {   // mdf: [mdf\0][uint32 ukuran asli][zlib]
			uLongf rawLen = (uLongf)(buf[4] | (buf[5] << 8) | (buf[6] << 16) | ((uLong)buf[7] << 24));
			if (rawLen == 0 || rawLen > (256u << 20)) { err = "ukuran mdf tidak masuk akal"; return false; }
			std::vector<uint8_t> raw(rawLen);
			if (uncompress(&raw[0], &rawLen, &buf[8], (uLong)(buf.size() - 8)) != Z_OK) { err = "gagal membuka mdf (zlib)"; return false; }
			raw.resize(rawLen); buf.swap(raw);
		}
		if (!file.load(buf.empty() ? nullptr : &buf[0], buf.size())) { err = std::string("bukan PSB yang valid: ") + file.error(); return false; }
		loaded = true; return true;
	}
};

static void logLine(const ttstr &s) { TVPAddLog(ttstr(TJS_W("[psbfile] ")) + s); }

static tjs_error TJS_INTF_METHOD factory_PSBFile(PSBFileNative **result, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	*result = new PSBFileNative();
	if (n >= 1 && p[0]->Type() == tvtString) {
		ttstr path(*p[0]);
		if (path.GetLen() > 0) {
			std::string err;
			if (!(*result)->loadStorage(path, err)) {
				delete *result; *result = nullptr;
				TVPThrowExceptionMessage((ttstr(TJS_W("PSBFile: gagal memuat ")) + path + ttstr(TJS_W(" : ")) + psbtjs::fromUtf8(err)).c_str());
			}
		}
	}
	return TJS_S_OK;
}

static tjs_error TJS_INTF_METHOD pf_load(tTJSVariant *r, tjs_int n, tTJSVariant **p, PSBFileNative *s) {
	if (n < 1) return TJS_E_BADPARAMCOUNT;
	ttstr path(*p[0]); std::string err;
	bool ok = s && s->loadStorage(path, err);
	if (!ok) logLine(ttstr(TJS_W("load gagal: ")) + path + ttstr(TJS_W(" : ")) + psbtjs::fromUtf8(err));
	if (r) *r = (tjs_int)(ok ? 1 : 0);
	return TJS_S_OK;
}

static tjs_error TJS_INTF_METHOD pf_getRoot(tTJSVariant *r, tjs_int n, tTJSVariant **p, PSBFileNative *s) {
	if (r) {
		if (s && s->loaded) {
			if (!s->haveRoot) { s->rootVar = psbtjs::convert(s->file, s->file.root); s->haveRoot = true; }
			*r = s->rootVar;
		} else r->Clear();
	}
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD pf_setRoot(tTJSVariant *r, tjs_int n, tTJSVariant **p, PSBFileNative *s) { return TJS_E_ACCESSDENYED; }

} // namespace

NCB_REGISTER_CLASS_DIFFER(PSBFile, PSBFileNative) {
	Factory(&factory_PSBFile);
	NCB_METHOD_RAW_CALLBACK(load, &pf_load, 0);
	NCB_PROPERTY_RAW_CALLBACK(root, &pf_getRoot, &pf_setRoot, 0);
}
