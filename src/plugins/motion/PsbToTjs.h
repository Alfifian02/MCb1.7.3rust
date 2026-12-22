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

inline tTJSVariant convert(const psb::File &f, const psb::Value &v, int depth = 0) {
	switch (v.t) {
	case psb::Value::Bool: return tTJSVariant((tjs_int)(v.b ? 1 : 0));
	case psb::Value::Int:
		if (v.i >= -2147483647LL - 1 && v.i <= 2147483647LL) return tTJSVariant((tjs_int)v.i);
		return tTJSVariant((tjs_int64)v.i);
	case psb::Value::Real: return tTJSVariant((double)v.d);
	case psb::Value::Str:  return tTJSVariant(fromUtf8(v.s));
	case psb::Value::Res: {
		const uint8_t *p = nullptr; size_t len = 0;
		if (!f.resource(v.r, p, len)) return tTJSVariant();
		tTJSVariantOctet *o = TJSAllocVariantOctet((const tjs_uint8 *)p, (tjs_uint)len);
		tTJSVariant r(o); if (o) o->Release(); return r;
	}
	case psb::Value::Arr: {
		if (depth > kMaxDepth) return tTJSVariant();
		iTJSDispatch2 *a = TJSCreateArrayObject();
		for (size_t i = 0; i < v.a.size(); i++) { tTJSVariant e = convert(f, v.a[i], depth + 1); a->PropSetByNum(TJS_MEMBERENSURE, (tjs_int)i, &e, a); }
		tTJSVariant r(a, a); a->Release(); return r;
	}
	case psb::Value::Obj: {
		if (depth > kMaxDepth) return tTJSVariant();
		iTJSDispatch2 *d = TJSCreateDictionaryObject();
		for (size_t i = 0; i < v.o.size(); i++) { tTJSVariant e = convert(f, v.o[i].second, depth + 1); d->PropSet(TJS_MEMBERENSURE, fromUtf8(v.o[i].first).c_str(), NULL, &e, d); }
		tTJSVariant r(d, d); d->Release(); return r;
	}
	default: return tTJSVariant();   // Null
	}
}

} // namespace psbtjs
#endif
