// PBDCore.h -- inti murni (hanya std::) untuk gambar ".pbd" ("KBAD100"). Dipisah dari engine agar bisa diuji di host.
//
// Format: 8 byte "KBAD100\0", lalu satu nilai mirip MessagePack: fixint, fixmap(0x80), fixarray(0x90),
// fixstr(0xa0; panjang dalam KARAKTER, isi UTF-16LE), 0xcc/cd/ce/cf = uint8/16/32/64 (little-endian),
// 0xd0..d3 = int8..64, 0xc0 nil, 0xc2/c3 bool, 0xca/cb float, 0xd9/da str, 0xdc/dd array, 0xde/df map.
// Isi: array; [0] = {width,height}; [1..] = layer {layerFilename,left,top,opacity,visible,...}.
// Urutan: layer PERTAMA di daftar adalah yang PALING ATAS (sama dengan konvensi .pimg).
#ifndef TVP_PBDCORE_H
#define TVP_PBDCORE_H
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <utility>

namespace pbd {

struct Value {
	enum Type { Nil, Int, Str, Arr, Map } t = Nil;
	int64_t i = 0;
	std::u16string s;
	std::vector<Value> a;
	std::vector<std::pair<std::u16string, Value> > m;
	const Value *find(const char16_t *key) const {
		for (size_t k = 0; k < m.size(); k++) if (m[k].first == key) return &m[k].second;
		return nullptr;
	}
};

struct Layer {
	std::u16string file;
	int left = 0, top = 0, opacity = 255;
	bool visible = true;
};

class Reader {
	const uint8_t *p, *e;
public:
	bool ok = true;
	Reader(const uint8_t *b, size_t n) : p(b), e(b + n) {}
	size_t pos(const uint8_t *base) const { return (size_t)(p - base); }
	bool need(size_t n) { if ((size_t)(e - p) < n) ok = false; return ok; }
	uint64_t u(int n) { if (!need(n)) return 0; uint64_t v = 0; for (int k = n - 1; k >= 0; k--) v = (v << 8) | p[k]; p += n; return v; }
	int64_t sgn(int n) { uint64_t v = u(n); if (!ok) return 0; if (n < 8) { uint64_t m = 1ull << (n * 8 - 1); if (v & m) return (int64_t)v - (int64_t)(m << 1); } return (int64_t)v; }
	std::u16string str(size_t n) {
		std::u16string r;
		if (!need(n * 2)) return r;
		for (size_t k = 0; k < n; k++) r.push_back((char16_t)(p[2 * k] | (p[2 * k + 1] << 8)));
		p += n * 2; return r;
	}
	bool value(Value &v, int depth) {
		if (depth > 32 || !need(1)) { ok = false; return false; }
		uint8_t t = *p++;
		if (t <= 0x7f) { v.t = Value::Int; v.i = t; return true; }
		if (t >= 0xe0) { v.t = Value::Int; v.i = (int)t - 256; return true; }
		size_t n = 0;
		if (t >= 0x80 && t <= 0x8f) return map(v, t & 0x0f, depth);
		if (t >= 0x90 && t <= 0x9f) return arr(v, t & 0x0f, depth);
		if (t >= 0xa0 && t <= 0xbf) { v.t = Value::Str; v.s = str(t & 0x1f); return ok; }
		switch (t) {
		case 0xc0: v.t = Value::Nil; return true;
		case 0xc2: v.t = Value::Int; v.i = 0; return true;
		case 0xc3: v.t = Value::Int; v.i = 1; return true;
		case 0xca: u(4); v.t = Value::Nil; return ok;
		case 0xcb: u(8); v.t = Value::Nil; return ok;
		case 0xcc: v.t = Value::Int; v.i = (int64_t)u(1); return ok;
		case 0xcd: v.t = Value::Int; v.i = (int64_t)u(2); return ok;
		case 0xce: v.t = Value::Int; v.i = (int64_t)u(4); return ok;
		case 0xcf: v.t = Value::Int; v.i = (int64_t)u(8); return ok;
		case 0xd0: v.t = Value::Int; v.i = sgn(1); return ok;
		case 0xd1: v.t = Value::Int; v.i = sgn(2); return ok;
		case 0xd2: v.t = Value::Int; v.i = sgn(4); return ok;
		case 0xd3: v.t = Value::Int; v.i = sgn(8); return ok;
		case 0xd9: n = (size_t)u(1); v.t = Value::Str; v.s = str(n); return ok;
		case 0xda: n = (size_t)u(2); v.t = Value::Str; v.s = str(n); return ok;
		case 0xdc: return arr(v, (size_t)u(2), depth);
		case 0xdd: return arr(v, (size_t)u(4), depth);
		case 0xde: return map(v, (size_t)u(2), depth);
		case 0xdf: return map(v, (size_t)u(4), depth);
		}
		ok = false; return false;
	}
	bool arr(Value &v, size_t n, int depth) {
		v.t = Value::Arr;
		if (n > (size_t)(e - p)) { ok = false; return false; }   // tiap elemen minimal 1 byte
		for (size_t k = 0; k < n && ok; k++) { Value x; if (!value(x, depth + 1)) return false; v.a.push_back(x); }
		return ok;
	}
	bool map(Value &v, size_t n, int depth) {
		v.t = Value::Map;
		if (n > (size_t)(e - p)) { ok = false; return false; }
		for (size_t k = 0; k < n && ok; k++) {
			Value key, val;
			if (!value(key, depth + 1) || key.t != Value::Str || !value(val, depth + 1)) { ok = false; return false; }
			v.m.push_back(std::make_pair(key.s, val));
		}
		return ok;
	}
};

inline int intOf(const Value *v, int def) { return (v && v->t == Value::Int) ? (int)v->i : def; }

// Mengurai berkas .pbd. Mengembalikan false + err bila rusak.
inline bool parse(const uint8_t *data, size_t size, int &W, int &H, std::vector<Layer> &layers, std::string &err) {
	static const char sig[8] = { 'K','B','A','D','1','0','0','\0' };
	if (size < 9) { err = "terlalu pendek"; return false; }
	for (int k = 0; k < 7; k++) if ((char)data[k] != sig[k]) { err = "bukan KBAD100"; return false; }
	Reader r(data + 8, size - 8);
	Value root;
	if (!r.value(root, 0) || root.t != Value::Arr || root.a.empty()) { err = "struktur tidak valid"; return false; }
	const Value &hd = root.a[0];
	W = intOf(hd.find(u"width"), 0); H = intOf(hd.find(u"height"), 0);
	if (W <= 0 || H <= 0 || W > 16384 || H > 16384) { err = "ukuran kanvas tidak valid"; return false; }
	layers.clear();
	for (size_t k = 1; k < root.a.size(); k++) {
		const Value &lv = root.a[k];
		if (lv.t != Value::Map) continue;
		const Value *f = lv.find(u"layerFilename");
		if (!f || f->t != Value::Str || f->s.empty()) continue;
		Layer L;
		L.file = f->s;
		L.left = intOf(lv.find(u"left"), 0);
		L.top = intOf(lv.find(u"top"), 0);
		L.opacity = intOf(lv.find(u"opacity"), 255);
		L.visible = intOf(lv.find(u"visible"), 1) != 0;
		layers.push_back(L);
	}
	return true;
}

// Alpha-blend "src over dst" (piksel 0xAARRGGBB, tidak premultiplied). dst = kanvas dw x dh; src ditaruh di (left,top).
inline void blendOver(uint32_t *dst, int dw, int dh, const uint32_t *src, int sw, int sh, int left, int top, int opacity) {
	if (opacity <= 0) return;
	if (opacity > 255) opacity = 255;
	for (int y = 0; y < sh; y++) {
		int dy = top + y; if (dy < 0 || dy >= dh) continue;
		for (int x = 0; x < sw; x++) {
			int dx = left + x; if (dx < 0 || dx >= dw) continue;
			uint32_t c = src[(size_t)y * sw + x];
			uint32_t sa = ((c >> 24) & 0xff) * (uint32_t)opacity / 255;
			if (sa == 0) continue;
			uint32_t &d = dst[(size_t)dy * dw + dx];
			uint32_t da = d >> 24;
			if (sa == 255 || da == 0) { d = (sa << 24) | (c & 0xffffff); continue; }
			uint32_t oa = sa + da * (255 - sa) / 255;           // alpha hasil
			uint32_t out = oa << 24;
			for (int sh2 = 16; sh2 >= 0; sh2 -= 8) {
				uint32_t sc = (c >> sh2) & 0xff, dc = (d >> sh2) & 0xff;
				uint32_t v = (sc * sa * 255 + dc * da * (255 - sa)) / (oa * 255);
				if (v > 255) v = 255;
				out |= v << sh2;
			}
			d = out;
		}
	}
}

} // namespace pbd
#endif
