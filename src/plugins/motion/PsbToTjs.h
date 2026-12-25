// PsbToTjs.h -- psb::Value -> tTJSVariant (pohon TJS lengkap) untuk kelas PSBFile.  [k2-S20]
//   Null -> void | Bool -> 0/1 | Int -> int / int64 | Real -> real | Str -> String (UTF-8 -> tjs_char)
//   Res  -> Octet (data mentah resource, termasuk resource "extra") | Arr -> Array | Obj -> Dictionary
// Header-only agar bisa diuji di host (tests/tjs_host/psbtotjs_test.sh) tanpa ncbind.
#ifndef PsbToTjsH
#define PsbToTjsH

#include "tjsCommHead.h"
#include "tjsVariant.h"
#include "tjsArray.h"
#include "tjsDictionary.h"
#include "MotionCore.h"
#include <string>
#include <unordered_map>
#include <memory>
#include "tjsObject.h"

namespace psbtjs {

inline ttstr fromUtf8(const std::string &s) {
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

// depth > kMaxDepth -> void (mencegah rekursi tak terbatas pada berkas rusak)
enum { kMaxDepth = 100 };

// [k2-S40] skenario besar berisi ratusan ribu string tetapi hanya ribuan yang unik: satu ttstr dipakai bersama
// (ttstr ber-refcount, nilai string TJS tidak bisa diubah di tempat), termasuk sebagai nama anggota Dictionary.
typedef std::unordered_map<std::string, ttstr> StrPool;

inline const ttstr &pooled(StrPool &pool, const std::string &s) {
	StrPool::iterator i = pool.find(s);
	if (i == pool.end()) i = pool.emplace(s, fromUtf8(s)).first;
	return i->second;
}

inline tTJSVariant convert(const psb::File &f, const psb::Value &v, StrPool &pool, int depth) {
	switch (v.t) {
	case psb::Value::Bool: return tTJSVariant((tjs_int)(v.b ? 1 : 0));
	case psb::Value::Int:
		if (v.i >= -2147483647LL - 1 && v.i <= 2147483647LL) return tTJSVariant((tjs_int)v.i);
		return tTJSVariant((tjs_int64)v.i);
	case psb::Value::Real: return tTJSVariant((double)v.d);
	case psb::Value::Str:  return tTJSVariant(pooled(pool, v.s));
	case psb::Value::Res: {
		const uint8_t *p = nullptr; size_t len = 0;
		if (!f.resource(v.r, p, len)) return tTJSVariant();
		tTJSVariantOctet *o = TJSAllocVariantOctet((const tjs_uint8 *)p, (tjs_uint)len);
		tTJSVariant r(o); if (o) o->Release(); return r;
	}
	case psb::Value::Arr: {
		if (depth > kMaxDepth) return tTJSVariant();
		iTJSDispatch2 *a = TJSCreateArrayObject();
		for (size_t i = 0; i < v.a.size(); i++) { tTJSVariant e = convert(f, v.a[i], pool, depth + 1); a->PropSetByNum(TJS_MEMBERENSURE, (tjs_int)i, &e, a); }
		tTJSVariant r(a, a); a->Release(); return r;
	}
	case psb::Value::Obj: {
		if (depth > kMaxDepth) return tTJSVariant();
		iTJSDispatch2 *d = TJSCreateDictionaryObject();
		for (size_t i = 0; i < v.o.size(); i++) {
			tTJSVariant e = convert(f, v.o[i].second, pool, depth + 1);
			const ttstr &key = pooled(pool, v.o[i].first);
			if (key.IsEmpty()) d->PropSet(TJS_MEMBERENSURE, TJS_W(""), NULL, &e, d);
			else d->PropSetByVS(TJS_MEMBERENSURE, key.AsVariantStringNoAddRef(), &e, d);
		}
		tTJSVariant r(d, d); d->Release(); return r;
	}
	default: return tTJSVariant();   // Null
	}
}

inline tTJSVariant convert(const psb::File &f, const psb::Value &v) { StrPool pool; return convert(f, v, pool, 0); }

// [k2-S41/S42] Konversi malas untuk skenario .scn: scenes[i].lines dan scenes[i].texts (hampir seluruh isi berkas)
// baru dikonversi saat pertama kali dibaca skrip. StorageData dan flowchart hanya memerlukan sebagian kecil.
// Tiap baris/teks disimpan sebagai objek properti (ObjThis kosong: getter menerima pemiliknya sebagai objthis); saat dibaca ia mengonversi, lalu menimpa dirinya dengan nilai asli.
// psb::File ditahan lewat shared_ptr karena bisa dibaca setelah PSBFile di-invalidate.
class LazyMember : public tTJSDispatch {
	std::shared_ptr<const psb::File> file;
	std::shared_ptr<StrPool> pool;
	const psb::Value *src;
	ttstr key;
	tjs_int index;   // >= 0: anggota Array (lines[i]/texts[i]), bukan anggota Dictionary
	int depth;
	tTJSVariant value;

	// timpa anggota di objthis hanya bila masih berisi objek ini (atau dipaksa oleh penulisan skrip)
	void store(iTJSDispatch2 *objthis, const tTJSVariant &v, bool force) {
		if (!objthis || objthis == this) return;
		if (!force) {
			tTJSVariant cur;
			tjs_error hr = index >= 0 ? objthis->PropGetByNum(TJS_IGNOREPROP, index, &cur, objthis)
				: objthis->PropGet(TJS_IGNOREPROP, key.c_str(), NULL, &cur, objthis);
			if (TJS_FAILED(hr)) return;
			if (cur.Type() != tvtObject || cur.AsObjectNoAddRef() != this) return;
		}
		tTJSVariant tmp(v);
		if (index >= 0) objthis->PropSetByNum(TJS_MEMBERENSURE | TJS_IGNOREPROP, index, &tmp, objthis);
		else objthis->PropSet(TJS_MEMBERENSURE | TJS_IGNOREPROP, key.c_str(), NULL, &tmp, objthis);
	}
public:
	LazyMember(const std::shared_ptr<const psb::File> &f, const std::shared_ptr<StrPool> &p, const psb::Value *v, const ttstr &k, int d, tjs_int i = -1)
		: file(f), pool(p), src(v), key(k), index(i), depth(d) {}

	// konversi (sekali) tanpa menimpa apa pun
	iTJSDispatch2 *target() {
		if (src) { value = convert(*file, *src, *pool, depth); src = nullptr; file.reset(); pool.reset(); }
		return value.Type() == tvtObject ? value.AsObjectNoAddRef() : nullptr;
	}

	// Kode yang mengambil anggota MENTAH (TJS_IGNOREPROP: Scripts.foreach, Scripts.clone, Array.assign, operator &)
	// memegang objek ini, bukan nilainya: semua operasi diteruskan ke nilai asli.
#define K2_FWD(call) iTJSDispatch2 *t = target(); if (!t) return TJS_E_NOTIMPL; return t->call
	tjs_error TJS_INTF_METHOD PropGetByNum(tjs_uint32 f, tjs_int n, tTJSVariant *r, iTJSDispatch2 *) override { K2_FWD(PropGetByNum(f, n, r, t)); }
	tjs_error TJS_INTF_METHOD PropSetByNum(tjs_uint32 f, tjs_int n, const tTJSVariant *v, iTJSDispatch2 *) override { K2_FWD(PropSetByNum(f, n, v, t)); }
	tjs_error TJS_INTF_METHOD FuncCall(tjs_uint32 f, const tjs_char *m, tjs_uint32 *h, tTJSVariant *r, tjs_int n, tTJSVariant **a, iTJSDispatch2 *) override { K2_FWD(FuncCall(f, m, h, r, n, a, t)); }
	tjs_error TJS_INTF_METHOD GetCount(tjs_int *r, const tjs_char *m, tjs_uint32 *h, iTJSDispatch2 *) override { K2_FWD(GetCount(r, m, h, t)); }
	tjs_error TJS_INTF_METHOD EnumMembers(tjs_uint32 f, tTJSVariantClosure *c, iTJSDispatch2 *) override { K2_FWD(EnumMembers(f, c, t)); }
	tjs_error TJS_INTF_METHOD IsInstanceOf(tjs_uint32 f, const tjs_char *m, tjs_uint32 *h, const tjs_char *cls, iTJSDispatch2 *) override { K2_FWD(IsInstanceOf(f, m, h, cls, t)); }
	tjs_error TJS_INTF_METHOD DeleteMember(tjs_uint32 f, const tjs_char *m, tjs_uint32 *h, iTJSDispatch2 *) override { K2_FWD(DeleteMember(f, m, h, t)); }
	tjs_error TJS_INTF_METHOD NativeInstanceSupport(tjs_uint32 f, tjs_int32 id, iTJSNativeInstance **p) override { K2_FWD(NativeInstanceSupport(f, id, p)); }
#undef K2_FWD

	tjs_error TJS_INTF_METHOD PropGet(tjs_uint32 flag, const tjs_char *membername, tjs_uint32 *hint, tTJSVariant *result, iTJSDispatch2 *objthis) override {
		if (membername) { iTJSDispatch2 *t = target(); return t ? t->PropGet(flag, membername, hint, result, t) : TJS_E_MEMBERNOTFOUND; }
		AddRef();   // menimpa anggota bisa melepas referensi terakhir ke objek ini
		target();
		if (result) *result = value;
		store(objthis, value, false);
		Release();
		return TJS_S_OK;
	}
	tjs_error TJS_INTF_METHOD PropSet(tjs_uint32 flag, const tjs_char *membername, tjs_uint32 *hint, const tTJSVariant *param, iTJSDispatch2 *objthis) override {
		if (membername) { iTJSDispatch2 *t = target(); return t ? t->PropSet(flag, membername, hint, param, t) : TJS_E_MEMBERNOTFOUND; }
		if (!param) return TJS_E_INVALIDPARAM;
		AddRef();
		value = *param; src = nullptr; file.reset(); pool.reset();
		store(objthis, value, true);
		Release();
		return TJS_S_OK;
	}
};

inline void putMember(iTJSDispatch2 *d, const ttstr &key, tTJSVariant &v) {
	if (key.IsEmpty()) d->PropSet(TJS_MEMBERENSURE | TJS_IGNOREPROP, TJS_W(""), NULL, &v, d);
	else d->PropSetByVS(TJS_MEMBERENSURE | TJS_IGNOREPROP, key.AsVariantStringNoAddRef(), &v, d);
}

// Array yang tiap anggotanya (Array/Dictionary) baru dikonversi saat dibaca; .count langsung tersedia.
inline tTJSVariant lazyArray(const std::shared_ptr<const psb::File> &f, const std::shared_ptr<StrPool> &pool, const psb::Value &v, int depth) {
	iTJSDispatch2 *a = TJSCreateArrayObject();
	for (size_t i = 0; i < v.a.size(); i++) {
		const psb::Value &child = v.a[i];
		tTJSVariant e;
		if (child.t == psb::Value::Arr || child.t == psb::Value::Obj) {
			iTJSDispatch2 *p = new LazyMember(f, pool, &child, ttstr(), depth + 1, (tjs_int)i);
			e = tTJSVariant(p);
			p->Release();
		} else e = convert(*f, child, *pool, depth + 1);
		a->PropSetByNum(TJS_MEMBERENSURE | TJS_IGNOREPROP, (tjs_int)i, &e, a);
	}
	tTJSVariant r(a, a); a->Release(); return r;
}

// where: 0 = akar, 1 = array "scenes", 2 = satu adegan
inline tTJSVariant convertScn(const std::shared_ptr<const psb::File> &f, const std::shared_ptr<StrPool> &pool, const psb::Value &v, int where, int depth) {
	if (where == 1 && v.t == psb::Value::Arr) {
		iTJSDispatch2 *a = TJSCreateArrayObject();
		for (size_t i = 0; i < v.a.size(); i++) {
			tTJSVariant e = convertScn(f, pool, v.a[i], 2, depth + 1);
			a->PropSetByNum(TJS_MEMBERENSURE, (tjs_int)i, &e, a);
		}
		tTJSVariant r(a, a); a->Release(); return r;
	}
	if ((where == 0 || where == 2) && v.t == psb::Value::Obj) {
		iTJSDispatch2 *d = TJSCreateDictionaryObject();
		for (size_t i = 0; i < v.o.size(); i++) {
			const std::string &name = v.o[i].first;
			const psb::Value &child = v.o[i].second;
			const ttstr &key = pooled(*pool, name);
			tTJSVariant e;
			if (where == 2 && child.t == psb::Value::Arr && (name == "lines" || name == "texts")) {
				e = lazyArray(f, pool, child, depth + 1);
			} else if (where == 0 && name == "scenes") {
				e = convertScn(f, pool, child, 1, depth + 1);
			} else {
				e = convert(*f, child, *pool, depth + 1);
			}
			putMember(d, key, e);
		}
		tTJSVariant r(d, d); d->Release(); return r;
	}
	return convert(*f, v, *pool, depth);
}

inline tTJSVariant convertLazy(const std::shared_ptr<const psb::File> &f) {
	std::shared_ptr<StrPool> pool(new StrPool());
	return convertScn(f, pool, f->root, 0, 0);
}

} // namespace psbtjs
#endif
