// MotionRender.h -- lapisan di atas MotionCore.h (hanya std::): Scene (satu berkas PSB + indeks ikon), Playback (waktu/loop)
// dan rasterizer ikon ke buffer BGRA (urutan byte B,G,R,A = ARGB native TVP, little-endian).
// Rasterizer meniru aritmetika Pillow (bilinear pada piksel PREMULTIPLIED, un-premultiply, alpha_composite integer 7-bit)
// sehingga bisa diuji golden terhadap psbtools/mtnref.py (tests/tjs_host/motion_test.sh).
// Sub-motion (layer tipe 3) didukung. Belum ada: clip (tipe 7), mask/stencil (tipe 12), mode blend `bm`, `color` (tint), mesh/bezier patch, variable/parameter, emote.
#ifndef TVP_MOTIONRENDER_H
#define TVP_MOTIONRENDER_H
#include "MotionCore.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <thread>

namespace motion {

struct Icon {
	const psb::Value *v = nullptr;
	int w = 0, h = 0;
	double ox = 0, oy = 0;
	std::vector<uint8_t> pm;          // R,G,B,A (B<->R sudah ditukar dari data PSB), premultiplied: c' = MULDIV255(c, a)
	bool ready = false, bad = false;
	bool opaque = false;              // [k2-S26] semua alpha = 255
	std::string why;
};

class Scene {
public:
	psb::File file;
	std::string path;
	int W = 0, H = 0;
	double screenOriginX = 0, screenOriginY = 0;   // screenSize.originX/Y (dicatat saja; kanvas memakai W/2,H/2 -- terverifikasi)
	std::map<std::string, Icon> icons;             // kunci "src/<grup>/<ikon>"
	size_t decodedBytes = 0;

	// Panggil setelah file.load() sukses. false bila bukan berkas motion (tanpa object/source).
	bool init() {
		const psb::Value &r = file.root;
		if (r.t != psb::Value::Obj) return false;
		const psb::Value *ss = r.get("screenSize");
		if (ss && ss->t == psb::Value::Obj) {
			W = (int)numOr(ss, "width", 0); H = (int)numOr(ss, "height", 0);
			screenOriginX = numOr(ss, "originX", 0); screenOriginY = numOr(ss, "originY", 0);
		}
		const psb::Value *src = r.get("source");
		if (src && src->t == psb::Value::Obj) {
			for (size_t g = 0; g < src->o.size(); g++) {
				const psb::Value *ic = src->o[g].second.get("icon");
				if (!ic || ic->t != psb::Value::Obj) continue;
				for (size_t k = 0; k < ic->o.size(); k++) {
					const psb::Value &v = ic->o[k].second;
					Icon I; I.v = &v;
					I.w = (int)numOr(&v, "width", 0); I.h = (int)numOr(&v, "height", 0);
					I.ox = numOr(&v, "originX", 0); I.oy = numOr(&v, "originY", 0);
					icons["src/" + src->o[g].first + "/" + ic->o[k].first] = I;
				}
			}
		}
		const psb::Value *obj = r.get("object");
		return obj && obj->t == psb::Value::Obj;
	}

	bool iconOrigin(const std::string &key, double &ox, double &oy) const {
		std::map<std::string, Icon>::const_iterator it = icons.find(key);
		if (it == icons.end()) return false;
		ox = it->second.ox; oy = it->second.oy; return true;
	}

	// Dekode ikon (RL) sekali; nullptr bila gagal (alasan di Icon::why).
	Icon *icon(const std::string &key) {
		std::map<std::string, Icon>::iterator it = icons.find(key);
		if (it == icons.end()) return nullptr;
		Icon &I = it->second;
		if (I.ready) return &I;
		if (I.bad) return nullptr;
		const psb::Value *cmp = I.v->get("compress");
		if (cmp && cmp->t == psb::Value::Str && cmp->s != "RL") { I.bad = true; I.why = "format tekstur tidak didukung: " + cmp->s; return nullptr; }
		const psb::Value *px = I.v->get("pixel");
		const uint8_t *p = nullptr; size_t n = 0;
		if (I.w <= 0 || I.h <= 0 || (size_t)I.w * (size_t)I.h > (size_t)64 * 1024 * 1024) { I.bad = true; I.why = "ukuran ikon tidak wajar"; return nullptr; }
		if (!px || px->t != psb::Value::Res || !file.resource(px->r, p, n)) { I.bad = true; I.why = "resource piksel tidak ada"; return nullptr; }
		// [k2-S20] Dua bentuk tekstur: RGBA8 (4 byte/piksel) atau berpalet ('pal': 256 entri RGBA, piksel = indeks 1 byte; m2logo.mtn).
		// Keduanya bisa RL atau tanpa 'compress' (data mentah).
		const size_t count = (size_t)I.w * (size_t)I.h;
		const bool rl = cmp && cmp->t == psb::Value::Str;
		const psb::Value *pal = I.v->get("pal");
		if (pal && pal->t == psb::Value::Res) {
			const uint8_t *pp = nullptr; size_t pn = 0;
			if (!file.resource(pal->r, pp, pn) || pn < 4 || pn % 4) { I.bad = true; I.why = "palet tidak valid"; return nullptr; }
			std::vector<uint8_t> idx;
			if (rl) { if (!psb::rlDecode(p, n, count, idx, 1)) { I.bad = true; I.why = "dekode RL (palet) gagal"; return nullptr; } }
			else { if (n < count) { I.bad = true; I.why = "data indeks kurang"; return nullptr; } idx.assign(p, p + count); }
			I.pm.assign(count * 4, 0);
			for (size_t k = 0; k < count; k++) { size_t c = (size_t)idx[k] * 4; if (c + 4 <= pn) for (int q = 0; q < 4; q++) I.pm[k * 4 + q] = pp[c + q]; }
		} else if (rl) {
			if (!psb::rlDecode(p, n, count * 4, I.pm)) { I.bad = true; I.why = "dekode RL gagal"; I.pm.clear(); return nullptr; }
		} else {
			if (n < count * 4) { I.bad = true; I.why = "data piksel kurang"; return nullptr; }
			I.pm.assign(p, p + count * 4);
		}
		for (size_t k = 0; k < I.pm.size(); k += 4) {
			// [k2-S20] Data tekstur PSB berurutan B,G,R,A, tetapi layer yang tampil di perangkat (fork Android) memperlakukan byte sebagai
			// R,G,B,A: tanpa penukaran, merah/biru tertukar di layar (foto perangkat: kulit biru, gitar cyan; setelah ditukar: benar).
			// Jadi R dan B DITUKAR di sini. Akibatnya buffer ikon/kanvas motion berurutan R,G,B,A (uji host motion_test menulisnya apa adanya).
			uint8_t t = I.pm[k]; I.pm[k] = I.pm[k + 2]; I.pm[k + 2] = t;
			unsigned a = I.pm[k + 3];
			for (int q = 0; q < 3; q++) { unsigned tmp = I.pm[k + q] * a + 128; I.pm[k + q] = (uint8_t)(((tmp >> 8) + tmp) >> 8); }
		}
		I.opaque = true;
		for (size_t k = 3; k < I.pm.size(); k += 4) if (I.pm[k] != 255) { I.opaque = false; break; }
		I.ready = true; decodedBytes += I.pm.size();
		return &I;
	}

	const psb::Value *objects() const { return file.root.get("object"); }

	// Objek bawaan (== "chara"): root.label bila ada di `object`, jika tidak objek pertama. ASUMSI: root.label = chara bawaan.
	std::string defaultChara() const {
		const psb::Value *obj = objects(); if (!obj || obj->o.empty()) return std::string();
		const psb::Value *l = file.root.get("label");
		if (l && l->t == psb::Value::Str && obj->get(l->s.c_str())) return l->s;
		return obj->o[0].first;
	}
	std::vector<std::string> motionLabels(const std::string &chara) const {
		std::vector<std::string> out;
		const psb::Value *obj = objects(); const psb::Value *c = obj ? obj->get(chara.c_str()) : nullptr;
		const psb::Value *m = c ? c->get("motion") : nullptr;
		if (m && m->t == psb::Value::Obj) for (size_t k = 0; k < m->o.size(); k++) out.push_back(m->o[k].first);
		return out;
	}
	// Cari motion: di `chara` dulu, lalu di semua objek. Mengisi foundChara.
	const psb::Value *findMotion(const std::string &chara, const std::string &label, std::string &foundChara) const {
		const psb::Value *obj = objects(); if (!obj) return nullptr;
		const psb::Value *c = obj->get(chara.c_str());
		const psb::Value *m = c ? c->get("motion") : nullptr;
		const psb::Value *r = (m && m->t == psb::Value::Obj) ? m->get(label.c_str()) : nullptr;
		if (r) { foundChara = chara; return r; }
		for (size_t k = 0; k < obj->o.size(); k++) {
			const psb::Value *mm = obj->o[k].second.get("motion");
			const psb::Value *rr = (mm && mm->t == psb::Value::Obj) ? mm->get(label.c_str()) : nullptr;
			if (rr) { foundChara = obj->o[k].first; return rr; }
		}
		return nullptr;
	}
};

// Keadaan pemutaran satu motion. Satuan waktu = frame (lastTime/loopTime/time di berkas).
struct Playback {
	std::shared_ptr<Scene> scene;
	std::string chara, label;
	const psb::Value *layers = nullptr;
	const psb::Value *motionObj = nullptr;
	Vars vars;   // bertahan melewati play() berikutnya
	double t = 0, lastTime = 0, loopTime = -1;
	bool active = false, finished = false;

	bool select(const std::shared_ptr<Scene> &sc, const std::string &wantChara, const std::string &wantLabel) {
		if (!sc) return false;
		std::string fc;
		const psb::Value *m = sc->findMotion(wantChara.empty() ? sc->defaultChara() : wantChara, wantLabel, fc);
		if (!m) return false;
		scene = sc; chara = fc; label = wantLabel;
		motionObj = m;
		const psb::Value *ly = m->get("layer"); layers = (ly && ly->t == psb::Value::Arr) ? ly : nullptr;
		lastTime = numOr(m, "lastTime", 0); loopTime = numOr(m, "loopTime", -1);
		t = 0; active = true; finished = false;
		return true;
	}
	void advance(double frames) {
		if (!active || frames <= 0) return;
		t += frames;
		if (loopTime >= 0 && lastTime > loopTime) {
			if (t >= lastTime) t = loopTime + std::fmod(t - lastTime, lastTime - loopTime);
		} else if (t >= lastTime) { t = lastTime; finished = true; }
	}
	// Waktu evaluasi: motion yang sudah selesai ditahan sedikit sebelum lastTime (frame pada lastTime bisa berupa penanda akhir).
	double evalTime() const { return (finished && lastTime > 0.001) ? lastTime - 0.001 : t; }
};

// ---- rasterizer ---------------------------------------------------------------------------------------------------
inline unsigned div255(unsigned a) { return ((a >> 8) + a) >> 8; }

// alpha_composite Pillow (piksel sumber straight-alpha, tujuan straight-alpha BGRA).
inline void compositePixel(uint8_t *dst, int sb, int sg, int sr, int sa) {
	if (sa <= 0) return;
	unsigned da = dst[3];
	if (sa >= 255 || da == 0) { dst[0] = (uint8_t)sb; dst[1] = (uint8_t)sg; dst[2] = (uint8_t)sr; dst[3] = (uint8_t)sa; return; }
	unsigned blend = da * (255u - (unsigned)sa);
	unsigned outa255 = (unsigned)sa * 255u + blend;
	unsigned coef1 = (unsigned)sa * 255u * 255u * 128u / outa255;
	unsigned coef2 = 255u * 128u - coef1;
	unsigned tb = (unsigned)sb * coef1 + dst[0] * coef2, tg = (unsigned)sg * coef1 + dst[1] * coef2, tr = (unsigned)sr * coef1 + dst[2] * coef2;
	dst[0] = (uint8_t)(div255(tb + (0x80u << 7)) >> 7);
	dst[1] = (uint8_t)(div255(tg + (0x80u << 7)) >> 7);
	dst[2] = (uint8_t)(div255(tr + (0x80u << 7)) >> 7);
	dst[3] = (uint8_t)div255(outa255 + 0x80u);
}

// [k2-S26] Jalur skala+geser (tanpa rotasi/miring), mis. zoom/pan latar. Koordinat kolom dihitung sekali per panggilan dan bilinear
// memproses dua kanal sekaligus dalam satu uint32 (16 bit per kanal, maks 65408: tanpa luapan), sehingga hasil interpolasinya
// identik dengan jalur umum. Un-premultiply lewat tabel. Ikon buram: alpha selalu tepat 255.
struct UnpremulTable {
	uint8_t v[256][256];
	UnpremulTable() { for (int a = 0; a < 256; a++) for (int c = 0; c < 256; c++) { int q = a ? (255 * c) / a : 0; v[a][c] = (uint8_t)(q > 255 ? 255 : q); } }
};
inline const UnpremulTable &unpremul() { static const UnpremulTable t; return t; }

struct AxisCol { int a, b, w; double d; };   // dua piksel sumber, bobot 8-bit (-1 = di tepi ikon), pecahan
inline bool axisSample(double in, int n, AxisCol &c) {
	if (in < 0 || in >= n) return false;
	in -= 0.5; const int a0 = (int)std::floor(in);
	c.d = in - a0;
	c.a = a0 < 0 ? 0 : (a0 > n - 1 ? n - 1 : a0);
	c.b = a0 + 1 < 0 ? 0 : (a0 + 1 > n - 1 ? n - 1 : a0 + 1);
	c.w = (a0 >= 0 && a0 + 1 < n) ? (int)(c.d * 256.0) : -1;
	return true;
}

inline size_t blitAxisRows(uint8_t *dst, ptrdiff_t pitch, const Icon &I, const double inv[6], int x0b, int x1b, int ys, int ye, double opacity) {
	const int IW = I.w, IH = I.h;
	std::vector<AxisCol> cols; cols.reserve((size_t)(x1b - x0b));
	int first = -1;
	for (int x = x0b; x < x1b; x++) {
		AxisCol c;
		if (!axisSample(inv[0] * (x + 0.5) + inv[2], IW, c)) continue;   // kolom yang sah selalu bersambungan
		if (first < 0) first = x;
		cols.push_back(c);
	}
	if (cols.empty()) return 0;
	const UnpremulTable &U = unpremul();
	const uint8_t *pm = I.pm.data();
	const bool full = opacity >= 0.999;
	size_t written = 0;
	const uint32_t M = 0x00FF00FFu, HALF = 0x00800080u;
	for (int y = ys; y < ye; y++) {
		AxisCol r;
		if (!axisSample(inv[4] * (y + 0.5) + inv[5], IH, r)) continue;
		const uint8_t *row0 = pm + (size_t)r.a * IW * 4, *row1 = pm + (size_t)r.b * IW * 4;
		uint8_t *d = dst + (ptrdiff_t)y * pitch + (ptrdiff_t)first * 4;
		const int wy = r.w, iwy = 256 - r.w;
		for (size_t k = 0; k < cols.size(); k++, d += 4) {
			const AxisCol &c = cols[k];
			const uint8_t *p00 = row0 + (size_t)c.a * 4, *p01 = row0 + (size_t)c.b * 4;
			const uint8_t *p10 = row1 + (size_t)c.a * 4, *p11 = row1 + (size_t)c.b * 4;
			int sa, sb, sg, sr;
			if (wy >= 0 && c.w >= 0) {
				const uint32_t wx = (uint32_t)c.w, iwx = 256u - wx;
				uint32_t a, b, e, f;
				std::memcpy(&a, p00, 4); std::memcpy(&b, p01, 4); std::memcpy(&e, p10, 4); std::memcpy(&f, p11, 4);
				const uint32_t l0 = (((a & M) * iwx + (b & M) * wx + HALF) >> 8) & M, l1 = (((e & M) * iwx + (f & M) * wx + HALF) >> 8) & M;
				const uint32_t h0 = ((((a >> 8) & M) * iwx + ((b >> 8) & M) * wx + HALF) >> 8) & M, h1 = ((((e >> 8) & M) * iwx + ((f >> 8) & M) * wx + HALF) >> 8) & M;
				const uint32_t lo = ((l0 * (uint32_t)iwy + l1 * (uint32_t)wy + HALF) >> 8) & M, hi = ((h0 * (uint32_t)iwy + h1 * (uint32_t)wy + HALF) >> 8) & M;
				sb = (int)(lo & 255u); sr = (int)(lo >> 16); sg = (int)(hi & 255u); sa = (int)(hi >> 16);   // byte 0,1,2,3 (little-endian)
			} else {   // tepi ikon: perhitungan double seperti jalur umum
				const double dx = c.d, dy = r.d;
				double ch[4];
				for (int q = 0; q < 4; q++) { double v1 = p00[q] * (1 - dx) + p01[q] * dx, v2 = p10[q] * (1 - dx) + p11[q] * dx; ch[q] = v1 + dy * (v2 - v1); }
				sa = I.opaque ? 255 : (int)ch[3]; sb = (int)ch[0]; sg = (int)ch[1]; sr = (int)ch[2];
			}
			if (sa <= 0) continue;
			if (sa < 255) { sb = U.v[sa][sb]; sg = U.v[sa][sg]; sr = U.v[sa][sr]; }
			if (!full) { sa = (int)(sa * opacity); if (sa <= 0) continue; }
			compositePixel(d, sb, sg, sr, sa);
			written++;
		}
	}
	return written;
}

// [k2-S20] Inti rasterizer untuk baris [ys, ye). Isi loop TIDAK diubah dari S19; tiap piksel tujuan hanya bergantung pada
// dirinya sendiri, sehingga baris boleh dikerjakan oleh beberapa thread dan hasilnya tetap identik bit demi bit.
inline size_t blitIconRows(uint8_t *dst, int dw, int dh, ptrdiff_t pitch, const Icon &I, const double inv[6], int x0b, int x1b, int ys, int ye, double opacity) {
	(void)dw; (void)dh;
	size_t written = 0;
	const uint8_t *pm = I.pm.data(); const int IW = I.w, IH = I.h;
	// [k2-S20] Jalur cepat: hanya translasi bulat (tanpa skala/rotasi). Di jalur umum dx=dy=0 sehingga hasil bilinear = piksel sumber
	// persis; hitungannya dilewati. Diuji bit demi bit terhadap S19 (blit_parallel_test).
	if (inv[0] == 1.0 && inv[4] == 1.0 && inv[1] == 0.0 && inv[3] == 0.0 && inv[2] == std::floor(inv[2]) && inv[5] == std::floor(inv[5])
		&& std::fabs(inv[2]) < 1e7 && std::fabs(inv[5]) < 1e7) {
		const int tx = (int)inv[2], ty = (int)inv[5];
		const int xs = std::max(x0b, -tx), xe = std::min(x1b, IW - tx);
		for (int y = ys; y < ye; y++) {
			const int sy = y + ty; if (sy < 0 || sy >= IH) continue;
			const uint8_t *src = pm + ((size_t)sy * IW + (size_t)(xs + tx)) * 4;
			uint8_t *d = dst + (ptrdiff_t)y * pitch + (ptrdiff_t)xs * 4;
			for (int x = xs; x < xe; x++, src += 4, d += 4) {
				int sa = src[3]; if (sa <= 0) continue;
				int sb = src[0], sg = src[1], sr = src[2];
				if (sa < 255) {
					int ub = (255 * sb) / sa, ug = (255 * sg) / sa, ur = (255 * sr) / sa;
					sb = ub > 255 ? 255 : ub; sg = ug > 255 ? 255 : ug; sr = ur > 255 ? 255 : ur;
				}
				if (opacity < 0.999) sa = (int)(sa * opacity);
				if (sa <= 0) continue;
				compositePixel(d, sb, sg, sr, sa);
				written++;
			}
		}
		return written;
	}
	if (inv[1] == 0.0 && inv[3] == 0.0) return blitAxisRows(dst, pitch, I, inv, x0b, x1b, ys, ye, opacity);
	for (int y = ys; y < ye; y++) {
		const double rx = inv[1] * (y + 0.5) + inv[2], ry = inv[4] * (y + 0.5) + inv[5];
		uint8_t *drow = dst + (ptrdiff_t)y * pitch;
		for (int x = x0b; x < x1b; x++) {
			double xin = inv[0] * (x + 0.5) + rx, yin = inv[3] * (x + 0.5) + ry;
			if (xin < 0 || xin >= IW || yin < 0 || yin >= IH) continue;
			xin -= 0.5; yin -= 0.5; int xa0 = (int)std::floor(xin), ya0 = (int)std::floor(yin); double dx = xin - xa0, dy = yin - ya0;
			int xa = xa0 < 0 ? 0 : (xa0 > IW - 1 ? IW - 1 : xa0), xb = xa0 + 1 < 0 ? 0 : (xa0 + 1 > IW - 1 ? IW - 1 : xa0 + 1);
			int ya = ya0 < 0 ? 0 : (ya0 > IH - 1 ? IH - 1 : ya0), yb = ya0 + 1 < 0 ? 0 : (ya0 + 1 > IH - 1 ? IH - 1 : ya0 + 1);
			const uint8_t *p00 = pm + ((size_t)ya * IW + xa) * 4, *p01 = pm + ((size_t)ya * IW + xb) * 4;
			const uint8_t *p10 = pm + ((size_t)yb * IW + xa) * 4, *p11 = pm + ((size_t)yb * IW + xb) * 4;
			int sa, sb, sg, sr;
			if (xa0 >= 0 && ya0 >= 0 && xa0 + 1 < IW && ya0 + 1 < IH) {
				// bagian dalam: bobot bilinear 8-bit (selisih <=1 level terhadap jalur double; lihat uji golden)
				const int wx = (int)(dx * 256.0), wy = (int)(dy * 256.0), iwx = 256 - wx, iwy = 256 - wy;
				{ int t0 = (p00[3] * iwx + p01[3] * wx + 128) >> 8, t1 = (p10[3] * iwx + p11[3] * wx + 128) >> 8; sa = (t0 * iwy + t1 * wy + 128) >> 8; }
				if (sa <= 0) continue;
				{ int t0 = (p00[0] * iwx + p01[0] * wx + 128) >> 8, t1 = (p10[0] * iwx + p11[0] * wx + 128) >> 8; sb = (t0 * iwy + t1 * wy + 128) >> 8; }
				{ int t0 = (p00[1] * iwx + p01[1] * wx + 128) >> 8, t1 = (p10[1] * iwx + p11[1] * wx + 128) >> 8; sg = (t0 * iwy + t1 * wy + 128) >> 8; }
				{ int t0 = (p00[2] * iwx + p01[2] * wx + 128) >> 8, t1 = (p10[2] * iwx + p11[2] * wx + 128) >> 8; sr = (t0 * iwy + t1 * wy + 128) >> 8; }
			} else {
				double ch[4];
				{ double v1 = p00[3] * (1 - dx) + p01[3] * dx, v2 = p10[3] * (1 - dx) + p11[3] * dx; ch[3] = v1 + dy * (v2 - v1); }
				sa = (int)ch[3];
				if (sa <= 0) continue;
				for (int q = 0; q < 3; q++) {
					double v1 = p00[q] * (1 - dx) + p01[q] * dx, v2 = p10[q] * (1 - dx) + p11[q] * dx;
					ch[q] = v1 + dy * (v2 - v1);
				}
				sb = (int)ch[0]; sg = (int)ch[1]; sr = (int)ch[2];   // piksel ikon = B,G,R,A (premultiplied)
			}
			if (sa < 255) {   // un-premultiply seperti PIL (RGBa -> RGBA)
				int up_b = (255 * sb) / sa, up_g = (255 * sg) / sa, up_r = (255 * sr) / sa;
				sb = up_b > 255 ? 255 : up_b; sg = up_g > 255 ? 255 : up_g; sr = up_r > 255 ? 255 : up_r;
			}
			if (opacity < 0.999) sa = (int)(sa * opacity);
			if (sa <= 0) continue;
			compositePixel(drow + (ptrdiff_t)x * 4, sb, sg, sr, sa);
			written++;
		}
	}
	return written;
}

// Jumlah thread rasterizer. Awal: min(inti, 4) (ponsel 8 inti masih butuh inti untuk audio/UI/skrip). setRenderThreads(1) = satu thread.
inline int &renderThreadsRef() { static int n = 0; return n; }
inline int renderThreads() {
	int n = renderThreadsRef();
	if (n > 0) return n;
	unsigned hw = std::thread::hardware_concurrency();
	return hw == 0 ? 1 : (int)std::min(hw, 4u);
}
inline void setRenderThreads(int n) { renderThreadsRef() = n; }

// Gambar satu ikon. m = piksel ikon -> piksel tujuan. dst = BGRA, pitch dalam byte. Hanya menyentuh bbox ikon di dalam tujuan.
// Mengembalikan jumlah piksel yang ditulis (untuk statistik/log).
inline size_t blitIcon(uint8_t *dst, int dw, int dh, ptrdiff_t pitch, const Icon &I, const Mat m, double opacity) {
	if (!I.ready || dw <= 0 || dh <= 0) return 0;
	double A = m[0][0], B = m[0][1], TX = m[0][2], C = m[1][0], D = m[1][1], TY = m[1][2];
	double det = A * D - B * C; if (std::fabs(det) < 1e-9) return 0;
	double inv[6] = { D / det, -B / det, (B * TY - D * TX) / det, -C / det, A / det, (C * TX - A * TY) / det };
	double xs[4] = { 0, (double)I.w, (double)I.w, 0 }, ys[4] = { 0, 0, (double)I.h, (double)I.h };
	double minx = 1e300, maxx = -1e300, miny = 1e300, maxy = -1e300;
	for (int k = 0; k < 4; k++) {
		double X = A * xs[k] + B * ys[k] + TX, Y = C * xs[k] + D * ys[k] + TY;
		minx = std::min(minx, X); maxx = std::max(maxx, X); miny = std::min(miny, Y); maxy = std::max(maxy, Y);
	}
	int x0b = (int)std::floor(std::max(minx, 0.0)), x1b = (int)std::ceil(std::min(maxx, (double)dw));
	int y0b = (int)std::floor(std::max(miny, 0.0)), y1b = (int)std::ceil(std::min(maxy, (double)dh));
	if (x1b > dw) x1b = dw;
	if (y1b > dh) y1b = dh;
	const int rows = y1b - y0b;
	if (rows <= 0 || x1b <= x0b) return 0;
	int nt = renderThreads();
	// bbox kecil: biaya membuat thread lebih besar daripada hasilnya
	if (nt <= 1 || rows < 96 || (size_t)(x1b - x0b) * (size_t)rows < 150000u)
		return blitIconRows(dst, dw, dh, pitch, I, inv, x0b, x1b, y0b, y1b, opacity);
	const int CHUNK = 16;   // penjadwalan dinamis: bbox miring/berotasi punya beban per baris yang tidak rata
	std::atomic<int> next(y0b);
	std::vector<size_t> part((size_t)nt, 0);
	auto work = [&](int idx) {
		size_t w = 0;
		for (;;) {
			int ys = next.fetch_add(CHUNK);
			if (ys >= y1b) break;
			w += blitIconRows(dst, dw, dh, pitch, I, inv, x0b, x1b, ys, std::min(ys + CHUNK, y1b), opacity);
		}
		part[(size_t)idx] = w;
	};
	std::vector<std::thread> th;
	for (int i = 1; i < nt; i++) {
		try { th.push_back(std::thread(work, i)); } catch (...) { break; }   // gagal membuat thread: sisanya dikerjakan thread yang ada
	}
	work(0);
	for (size_t i = 0; i < th.size(); i++) th[i].join();
	size_t written = 0;
	for (size_t i = 0; i < part.size(); i++) written += part[i];
	return written;
}

// [k2-S26] Kotak piksel tujuan sebuah perintah. covered = kotak yang PASTI ditimpa buram (ikon buram, tanpa rotasi, opacity penuh).
struct DstRect { int x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool inside(const DstRect &o) const { return x0 >= o.x0 && y0 >= o.y0 && x1 <= o.x1 && y1 <= o.y1; } };
inline bool boundsOf(const Icon &I, const Mat m, int dw, int dh, DstRect &r) {
	double xs[4] = { 0, (double)I.w, (double)I.w, 0 }, ys[4] = { 0, 0, (double)I.h, (double)I.h };
	double minx = 1e300, maxx = -1e300, miny = 1e300, maxy = -1e300;
	for (int k = 0; k < 4; k++) {
		double X = m[0][0] * xs[k] + m[0][1] * ys[k] + m[0][2], Y = m[1][0] * xs[k] + m[1][1] * ys[k] + m[1][2];
		minx = std::min(minx, X); maxx = std::max(maxx, X); miny = std::min(miny, Y); maxy = std::max(maxy, Y);
	}
	r.x0 = (int)std::floor(std::max(minx, 0.0)); r.x1 = (int)std::ceil(std::min(maxx, (double)dw));
	r.y0 = (int)std::floor(std::max(miny, 0.0)); r.y1 = (int)std::ceil(std::min(maxy, (double)dh));
	return r.x1 > r.x0 && r.y1 > r.y0;
}
inline bool coveredBy(const Icon &I, const Mat m, double opacity, int dw, int dh, DstRect &r) {
	if (!I.opaque || opacity < 0.999 || m[0][1] != 0.0 || m[1][0] != 0.0 || std::fabs(m[0][0]) < 1e-6 || std::fabs(m[1][1]) < 1e-6) return false;
	if (!boundsOf(I, m, dw, dh, r)) return false;
	// pusat piksel harus jatuh di dalam ikon (sama dengan uji di rasterizer)
	const double det = m[0][0] * m[1][1];
	const double ix = m[1][1] / det, tx = (0.0 * m[1][2] - m[1][1] * m[0][2]) / det, iy = m[0][0] / det, ty = (0.0 * m[0][2] - m[0][0] * m[1][2]) / det;
	auto out = [](double v, int n) { return v < 0 || v >= n; };
	while (r.x0 < r.x1 && out(ix * (r.x0 + 0.5) + tx, I.w)) r.x0++;
	while (r.x1 > r.x0 && out(ix * (r.x1 - 1 + 0.5) + tx, I.w)) r.x1--;
	while (r.y0 < r.y1 && out(iy * (r.y0 + 0.5) + ty, I.h)) r.y0++;
	while (r.y1 > r.y0 && out(iy * (r.y1 - 1 + 0.5) + ty, I.h)) r.y1--;
	return r.x1 > r.x0 && r.y1 > r.y0;
}

inline void collectPlayback(Playback &pb, const Mat root, std::vector<DrawCmd> &cmds) {
	Scene &sc = *pb.scene;
	auto io = [&](const std::string &s, double &ox, double &oy) { return sc.iconOrigin(s, ox, oy); };
	SubMotion sub = [&](const std::string &src, double &last, const psb::Value *&mo) -> const psb::Value * {   // "motion/<objek>/<motion>"
		size_t a = src.find('/'), b = a == std::string::npos ? a : src.find('/', a + 1);
		if (b == std::string::npos || src.compare(0, a, "motion") != 0) return nullptr;
		const psb::Value *o = sc.file.root.get("object");
		o = o ? o->get(src.substr(a + 1, b - a - 1).c_str()) : nullptr;
		o = o ? o->get("motion") : nullptr;
		o = o ? o->get(src.substr(b + 1).c_str()) : nullptr;
		if (!o) return nullptr;
		last = numOr(o, "lastTime", 0);
		mo = o;
		return o->get("layer");
	};
	collect(*pb.layers, pb.evalTime(), root, io, cmds, 32, sub, &pb.vars, pb.motionObj);
}

// [k2-S27] true bila satu lapisan buram menutup SELURUH tujuan: hasil tidak bergantung pada isi lama, jadi layer tidak perlu dibaca.
inline bool playbackCoversAll(Playback &pb, const Mat root, int dw, int dh) {
	if (!pb.active || !pb.layers || !pb.scene) return false;
	std::vector<DrawCmd> cmds;
	collectPlayback(pb, root, cmds);
	for (size_t c = cmds.size(); c-- > 0;) {
		Icon *I = pb.scene->icon(cmds[c].src);
		DstRect r;
		if (I && coveredBy(*I, cmds[c].m, cmds[c].opacity, dw, dh, r) && r.x0 == 0 && r.y0 == 0 && r.x1 == dw && r.y1 == dh) return true;
	}
	return false;
}

// Render satu motion pada waktu t ke tujuan BGRA. `root` = matriks motion -> tujuan (mis. translasi ke tengah + matriks dari game).
// stats (opsional): [0]=jumlah perintah, [1]=ikon gagal, [2]=piksel tertulis.
inline void renderPlayback(Playback &pb, const Mat root, uint8_t *dst, int dw, int dh, ptrdiff_t pitch, size_t *stats = nullptr, std::string *firstErr = nullptr) {
	if (!pb.active || !pb.layers || !pb.scene) return;
	Scene &sc = *pb.scene;
	std::vector<DrawCmd> cmds;
	collectPlayback(pb, root, cmds);
	size_t bad = 0, px = 0;
	std::vector<Icon *> ic(cmds.size(), nullptr);
	for (size_t c = 0; c < cmds.size(); c++) {
		ic[c] = sc.icon(cmds[c].src);
		if (!ic[c]) { bad++; if (firstErr && firstErr->empty()) *firstErr = cmds[c].src + ": " + sc.icons[cmds[c].src].why; }
	}
	// dari atas ke bawah: lewati perintah yang seluruhnya tertutup satu lapisan buram di atasnya
	std::vector<DstRect> covers;
	std::vector<char> skip(cmds.size(), 0);
	for (size_t c = cmds.size(); c-- > 0;) {
		if (!ic[c]) continue;
		DstRect b, v;
		if (boundsOf(*ic[c], cmds[c].m, dw, dh, b))
			for (size_t k = 0; k < covers.size() && !skip[c]; k++) if (b.inside(covers[k])) skip[c] = 1;
		if (!skip[c] && coveredBy(*ic[c], cmds[c].m, cmds[c].opacity, dw, dh, v)) covers.push_back(v);
	}
	for (size_t c = 0; c < cmds.size(); c++)
		if (ic[c] && !skip[c]) px += blitIcon(dst, dw, dh, pitch, *ic[c], cmds[c].m, cmds[c].opacity);
	if (stats) { stats[0] = cmds.size(); stats[1] = bad; stats[2] = px; }
}

} // namespace motion
#endif
