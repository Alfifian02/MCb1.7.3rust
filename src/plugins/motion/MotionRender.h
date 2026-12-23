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
#include <memory>
#include <thread>

namespace motion {

struct Icon {
	const psb::Value *v = nullptr;
	int w = 0, h = 0;
	double ox = 0, oy = 0;
	std::vector<uint8_t> pm;          // R,G,B,A (B<->R sudah ditukar dari data PSB), premultiplied: c' = MULDIV255(c, a)
	bool ready = false, bad = false;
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
	double t = 0, lastTime = 0, loopTime = -1;
	bool active = false, finished = false;

	bool select(const std::shared_ptr<Scene> &sc, const std::string &wantChara, const std::string &wantLabel) {
		if (!sc) return false;
		std::string fc;
		const psb::Value *m = sc->findMotion(wantChara.empty() ? sc->defaultChara() : wantChara, wantLabel, fc);
		if (!m) return false;
		scene = sc; chara = fc; label = wantLabel;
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

// Render satu motion pada waktu t ke tujuan BGRA. `root` = matriks motion -> tujuan (mis. translasi ke tengah + matriks dari game).
// stats (opsional): [0]=jumlah perintah, [1]=ikon gagal, [2]=piksel tertulis.
inline void renderPlayback(Playback &pb, const Mat root, uint8_t *dst, int dw, int dh, ptrdiff_t pitch, size_t *stats = nullptr, std::string *firstErr = nullptr) {
	if (!pb.active || !pb.layers || !pb.scene) return;
	Scene &sc = *pb.scene;
	std::vector<DrawCmd> cmds;
	auto io = [&](const std::string &s, double &ox, double &oy) { return sc.iconOrigin(s, ox, oy); };
	SubMotion sub = [&](const std::string &src, double &last) -> const psb::Value * {   // "motion/<objek>/<motion>"
		size_t a = src.find('/'), b = a == std::string::npos ? a : src.find('/', a + 1);
		if (b == std::string::npos || src.compare(0, a, "motion") != 0) return nullptr;
		const psb::Value *o = sc.file.root.get("object");
		o = o ? o->get(src.substr(a + 1, b - a - 1).c_str()) : nullptr;
		o = o ? o->get("motion") : nullptr;
		o = o ? o->get(src.substr(b + 1).c_str()) : nullptr;
		if (!o) return nullptr;
		last = numOr(o, "lastTime", 0);
		return o->get("layer");
	};
	collect(*pb.layers, pb.evalTime(), root, io, cmds, 32, sub);
	size_t bad = 0, px = 0;
	for (size_t c = 0; c < cmds.size(); c++) {
		Icon *I = sc.icon(cmds[c].src);
		if (!I) { bad++; if (firstErr && firstErr->empty()) *firstErr = cmds[c].src + ": " + sc.icons[cmds[c].src].why; continue; }
		px += blitIcon(dst, dw, dh, pitch, *I, cmds[c].m, cmds[c].opacity);
	}
	if (stats) { stats[0] = cmds.size(); stats[1] = bad; stats[2] = px; }
}

} // namespace motion
#endif
