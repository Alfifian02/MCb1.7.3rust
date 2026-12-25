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
#include "UtilStreams.h"
#include "tjsArray.h"
#include "motion/PsbToTjs.h"
#include "motion/ScnCache.h"
#include <zlib.h>
#include <string>
#include <vector>
#include <memory>
#include <map>

#define NCB_MODULE_NAME TJS_W("psbfile.dll")

namespace {

// sengaja tidak pernah dihapus: tTJSVariant tidak boleh dilepas setelah mesin TJS dimatikan
static psbtjs::ScnCache &scnCache() { static psbtjs::ScnCache *c = new psbtjs::ScnCache(); return *c; }

struct PSBFileNative {
	ttstr cacheKey; size_t srcBytes = 0;
	psb::File file;
	bool loaded;
	bool haveRoot;
	tTJSVariant rootVar;
	PSBFileNative() : loaded(false), haveRoot(false) {}

	// false bila berkas tidak ada / bukan PSB; err berisi alasan
	bool loadStorage(const ttstr &path, std::string &err) {
		loaded = false; haveRoot = false; rootVar.Clear(); cacheKey.Clear();
		if (psbtjs::ScnCache::cacheable(path)) {   // [k2-S38]
			cacheKey = TVPGetPlacedPath(path);
			if (!cacheKey.IsEmpty() && scnCache().get(cacheKey, rootVar, srcBytes)) { loaded = true; haveRoot = true; return true; }
		}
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
		srcBytes = buf.size();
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
			if (!s->haveRoot) { s->rootVar = psbtjs::convert(s->file, s->file.root); s->haveRoot = true;
				if (!s->cacheKey.IsEmpty()) scnCache().put(s->cacheKey, s->rootVar, s->srcBytes); }
			*r = s->rootVar;
		} else r->Clear();
	}
	return TJS_S_OK;
}
static tjs_error TJS_INTF_METHOD pf_setRoot(tTJSVariant *r, tjs_int n, tTJSVariant **p, PSBFileNative *s) { return TJS_E_ACCESSDENYED; }

// ---------------- media penyimpanan psb:// ----------------
// psdlayer.loadPIMG memberi tiap layer nama "psb://<nama pimg>/<layer_id>.tlg" lalu memuatnya lewat Layer.loadImages
// (log: 画像ロード失敗:psb://ev401a.pimg/8.tlg, Not supported media type "psb"). Di .pimg Kirikiri, piksel tiap layer adalah
// resource bernama "<id>.tlg" di akar PSB, jadi cukup disajikan apa adanya sebagai stream.  ASUMSI: belum diuji pada .pimg nyata.
static std::string asciiLower(std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }
static std::string narrowUtf8(const ttstr &s) {
	std::string o; const tjs_char *p = s.c_str();
	while (*p) { unsigned u = (unsigned)*p++; if (sizeof(tjs_char) == 2 && u >= 0xD800 && u < 0xDC00 && *p) u = 0x10000 + ((u - 0xD800) << 10) + ((unsigned)*p++ - 0xDC00);
		if (u < 0x80) o += (char)u; else if (u < 0x800) { o += (char)(0xC0 | (u >> 6)); o += (char)(0x80 | (u & 63)); }
		else if (u < 0x10000) { o += (char)(0xE0 | (u >> 12)); o += (char)(0x80 | ((u >> 6) & 63)); o += (char)(0x80 | (u & 63)); }
		else { o += (char)(0xF0 | (u >> 18)); o += (char)(0x80 | ((u >> 12) & 63)); o += (char)(0x80 | ((u >> 6) & 63)); o += (char)(0x80 | (u & 63)); } }
	return o;
}

class tPSBMedia : public iTVPStorageMedia {
	tjs_uint Ref;
	std::vector<std::pair<std::string, std::shared_ptr<PSBFileNative> > > cache;   // terbaru di belakang, maks. 4
	std::shared_ptr<PSBFileNative> get(const std::string &domain) {
		for (size_t i = 0; i < cache.size(); i++) if (cache[i].first == domain) { auto e = cache[i]; cache.erase(cache.begin() + i); cache.push_back(e); return e.second; }
		std::shared_ptr<PSBFileNative> f(new PSBFileNative()); std::string err;
		if (!f->loadStorage(psbtjs::fromUtf8(domain), err)) { logLine(ttstr(TJS_W("psb:// gagal memuat ")) + psbtjs::fromUtf8(domain) + ttstr(TJS_W(" : ")) + psbtjs::fromUtf8(err)); return nullptr; }
		cache.push_back(std::make_pair(domain, f));
		if (cache.size() > 4) cache.erase(cache.begin());
		return f;
	}
	bool find(const ttstr &name, std::shared_ptr<PSBFileNative> &f, const uint8_t *&p, size_t &len) {
		std::string n = asciiLower(narrowUtf8(name));
		if (n.compare(0, 2, "./") == 0) n.erase(0, 2);
		size_t slash = n.find('/'); if (slash == std::string::npos) return false;
		f = get(n.substr(0, slash)); if (!f) return false;
		std::string key = n.substr(slash + 1);
		for (auto &e : f->file.root.o) if (e.second.t == psb::Value::Res && asciiLower(e.first) == key) return f->file.resource(e.second.r, p, len);
		return false;
	}
public:
	tPSBMedia() : Ref(1) {}
	void TJS_INTF_METHOD AddRef() { Ref++; }
	void TJS_INTF_METHOD Release() { if (--Ref == 0) delete this; }
	void TJS_INTF_METHOD GetName(ttstr &name) { name = TJS_W("psb"); }
	void TJS_INTF_METHOD NormalizeDomainName(ttstr &name) { name.ToLowerCase(); }
	void TJS_INTF_METHOD NormalizePathName(ttstr &name) { name.ToLowerCase(); }
	bool TJS_INTF_METHOD CheckExistentStorage(const ttstr &name) { std::shared_ptr<PSBFileNative> f; const uint8_t *p = nullptr; size_t len = 0; return find(name, f, p, len); }
	tTJSBinaryStream *TJS_INTF_METHOD Open(const ttstr &name, tjs_uint32 flags) {
		std::shared_ptr<PSBFileNative> f; const uint8_t *p = nullptr; size_t len = 0;
		if (flags != TJS_BS_READ || !find(name, f, p, len)) TVPThrowExceptionMessage((ttstr(TJS_W("psb:// tidak ditemukan: ")) + name).c_str());
		tTVPMemoryStream *m = new tTVPMemoryStream();
		if (len) m->Write(p, (tjs_uint)len);
		m->Seek(0, TJS_BS_SEEK_SET);
		return m;
	}
	void TJS_INTF_METHOD GetListAt(const ttstr &, iTVPStorageLister *) {}
	void TJS_INTF_METHOD GetLocallyAccessibleName(ttstr &name) { name = TJS_W(""); }
};

static void registerPSBMedia() {
	static tPSBMedia *media = nullptr;
	if (!media) { media = new tPSBMedia(); TVPRegisterStorageMedia(media); }
}

} // namespace

NCB_PRE_REGIST_CALLBACK(registerPSBMedia);

NCB_REGISTER_CLASS_DIFFER(PSBFile, PSBFileNative) {
	Factory(&factory_PSBFile);
	NCB_METHOD_RAW_CALLBACK(load, &pf_load, 0);
	NCB_PROPERTY_RAW_CALLBACK(root, &pf_getRoot, &pf_setRoot, 0);
}
