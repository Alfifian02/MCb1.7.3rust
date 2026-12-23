// Uji kesetaraan bit-demi-bit: blitIcon (S20, multi-thread) vs blitIcon asli S19 (disalin apa adanya di bawah sebagai refBlitIcon).
// Tidak butuh berkas game: ikon dan matriks dibangkitkan acak (skala, rotasi, flip, di luar layar, opacity, alpha acak).
// Pakai: bash tests/tjs_host/blit_parallel_test.sh   (g++ -pthread; ASan+UBSan, lalu ThreadSanitizer bila tersedia)
#include "../../src/plugins/motion/MotionRender.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

using namespace motion;

// ---- salinan verbatim blitIcon S19 ----
static size_t refBlitIcon(uint8_t *dst, int dw, int dh, ptrdiff_t pitch, const Icon &I, const Mat m, double opacity) {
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
	size_t written = 0;
	const uint8_t *pm = I.pm.data(); const int IW = I.w, IH = I.h;
	for (int y = y0b; y < y1b; y++) {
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


// ---------------------------------------

static std::mt19937 rng(12345);
static double rnd(double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); }
static int rndi(int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); }

static void makeIcon(Icon &I, int w, int h, int mode) {
	I.w = w; I.h = h; I.ready = true; I.pm.assign((size_t)w * h * 4, 0);
	for (size_t k = 0; k < (size_t)w * h; k++) {
		unsigned a;
		if (mode == 0) a = 255;
		else if (mode == 1) a = (rndi(0, 3) == 0) ? 0 : (unsigned)rndi(0, 255);
		else a = (unsigned)(((k % w) * 255) / (w > 1 ? w - 1 : 1));
		unsigned b = rndi(0, 255), g = rndi(0, 255), r = rndi(0, 255);
		I.pm[k * 4 + 0] = (uint8_t)((b * a + 127) / 255); I.pm[k * 4 + 1] = (uint8_t)((g * a + 127) / 255);
		I.pm[k * 4 + 2] = (uint8_t)((r * a + 127) / 255); I.pm[k * 4 + 3] = (uint8_t)a;   // premultiplied
	}
}

int main() {
	int fails = 0, cases = 0, threaded = 0;
	const int DW = 1280, DH = 720;
	std::vector<uint8_t> base((size_t)DW * DH * 4), d1, d2;
	for (size_t k = 0; k < base.size(); k += 4) {
		unsigned a = (rndi(0, 2) == 0) ? 0 : (unsigned)rndi(0, 255);
		base[k] = rndi(0, 255); base[k + 1] = rndi(0, 255); base[k + 2] = rndi(0, 255); base[k + 3] = (uint8_t)a;
	}
	int threadCounts[] = { 1, 2, 3, 4, 8 };
	for (int iter = 0; iter < 60; iter++) {
		Icon I; int w = rndi(8, 1400), h = rndi(8, 900);
		if (iter % 7 == 0) { w = rndi(2, 40); h = rndi(2, 40); }   // ikon kecil -> jalur satu thread
		makeIcon(I, w, h, iter % 3);
		Mat m; double sc = rnd(0.25, 3.0), sy = rnd(0.25, 3.0), th = (iter % 4 == 0) ? 0.0 : rnd(-3.2, 3.2);
		if (iter % 5 == 0) sc = -sc;   // flip (det < 0)
		double c = cos(th), s = sin(th);
		m[0][0] = sc * c; m[0][1] = -sy * s; m[0][2] = rnd(-600, 1200);
		m[1][0] = sc * s; m[1][1] = sy * c;  m[1][2] = rnd(-400, 800);
		double op = (iter % 3 == 0) ? 1.0 : rnd(0.05, 1.0);
		for (int ti = 0; ti < 5; ti++) {
			d1 = base; d2 = base;
			setRenderThreads(1);   // referensi tidak memakai thread sama sekali
			size_t w1 = refBlitIcon(d1.data(), DW, DH, (ptrdiff_t)DW * 4, I, m, op);
			setRenderThreads(threadCounts[ti]);
			size_t w2 = blitIcon(d2.data(), DW, DH, (ptrdiff_t)DW * 4, I, m, op);
			cases++; if (threadCounts[ti] > 1 && w2 > 0) threaded++;
			if (w1 != w2 || memcmp(d1.data(), d2.data(), d1.size()) != 0) {
				fails++; printf("BEDA: iter=%d threads=%d icon=%dx%d written ref=%zu new=%zu\n", iter, threadCounts[ti], w, h, w1, w2);
			}
		}
	}
	// [k2-S20] translasi bulat murni (jalur cepat), termasuk sebagian/seluruhnya di luar layar
	for (int iter = 0; iter < 60; iter++) {
		Icon I; makeIcon(I, rndi(1, 900), rndi(1, 700), iter % 3);
		Mat m = {{1, 0, (double)rndi(-900, 1400)}, {0, 1, (double)rndi(-700, 800)}};
		double op = (iter % 2 == 0) ? 1.0 : rnd(0.05, 1.0);
		d1 = base; d2 = base; setRenderThreads(1 + iter % 4);
		size_t a = refBlitIcon(d1.data(), DW, DH, (ptrdiff_t)DW * 4, I, m, op);
		size_t b = blitIcon(d2.data(), DW, DH, (ptrdiff_t)DW * 4, I, m, op);
		cases++; if (a != b || memcmp(d1.data(), d2.data(), d1.size()) != 0) { fails++; printf("BEDA translasi: iter=%d\n", iter); }
	}
	// [k2-S26] skala+geser tanpa rotasi (jalur sumbu), termasuk cermin dan ikon buram
	for (int iter = 0; iter < 200; iter++) {
		Icon I; makeIcon(I, rndi(1, 900), rndi(1, 700), iter % 3); I.opaque = iter % 3 == 0;
		double sx = rnd(0.2, 3.5) * (iter % 5 == 0 ? -1 : 1), sy = rnd(0.2, 3.5) * (iter % 7 == 0 ? -1 : 1);
		Mat m = {{sx, 0, rnd(-900, 1400)}, {0, sy, rnd(-700, 800)}};
		double op = (iter % 2 == 0) ? 1.0 : rnd(0.05, 1.0);
		d1 = base; d2 = base; setRenderThreads(1 + iter % 4);
		size_t a = refBlitIcon(d1.data(), DW, DH, (ptrdiff_t)DW * 4, I, m, op);
		size_t b = blitIcon(d2.data(), DW, DH, (ptrdiff_t)DW * 4, I, m, op);
		int mx = 0; for (size_t k = 0; k < d1.size(); k++) mx = std::max(mx, abs((int)d1[k] - (int)d2[k]));
		cases++; if (a != b || mx > (I.opaque ? 1 : 0)) { fails++; printf("BEDA sumbu: iter=%d maks=%d\n", iter, mx); }
	}
	// [k2-S26] setiap piksel dalam kotak coveredBy() harus benar-benar tertimpa buram
	for (int iter = 0; iter < 300; iter++) {
		Icon I; makeIcon(I, rndi(1, 900), rndi(1, 700), 0); I.opaque = true;
		Mat m = {{rnd(0.2, 3.5) * (iter % 5 == 0 ? -1 : 1), 0, rnd(-900, 1400)}, {0, rnd(0.2, 3.5) * (iter % 7 == 0 ? -1 : 1), rnd(-700, 800)}};
		DstRect r; if (!coveredBy(I, m, 1.0, DW, DH, r)) continue;
		std::vector<uint8_t> z((size_t)DW * DH * 4, 0); setRenderThreads(1);
		blitIcon(z.data(), DW, DH, (ptrdiff_t)DW * 4, I, m, 1.0);
		size_t holes = 0; for (int y = r.y0; y < r.y1; y++) for (int x = r.x0; x < r.x1; x++) if (z[((size_t)y * DW + x) * 4 + 3] != 255) holes++;
		cases++; if (holes) { fails++; printf("LUBANG: iter=%d %zu\n", iter, holes); }
	}
	// pitch != lebar*4 (layer Kirikiri punya pitch berbeda dari lebar)
	{
		Icon I; makeIcon(I, 900, 700, 1);
		const int PW = DW + 24; std::vector<uint8_t> p1((size_t)PW * DH * 4, 7), p2; p2 = p1;
		Mat m = {{1.1, 0.2, 100}, {-0.15, 0.9, 30}};
		setRenderThreads(1); size_t a = refBlitIcon(p1.data(), DW, DH, (ptrdiff_t)PW * 4, I, m, 0.8);
		setRenderThreads(4); size_t b = blitIcon(p2.data(), DW, DH, (ptrdiff_t)PW * 4, I, m, 0.8);
		cases++; if (a != b || memcmp(p1.data(), p2.data(), p1.size()) != 0) { fails++; printf("BEDA: pitch khusus\n"); }
	}
	printf("kasus=%d (jalur multi-thread aktif pada >= %d), beda=%d\n", cases, threaded, fails);
	printf(fails ? "GAGAL\n" : "LULUS\n");
	return fails ? 1 : 0;
}
