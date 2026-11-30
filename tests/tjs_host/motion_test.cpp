// Uji golden MotionCore.h: parse .mtn, evaluasi pada beberapa waktu, rasterisasi (meniru sampling PIL), tulis RGB mentah.
// Perbandingan numerik terhadap renderer Python dilakukan motion_compare.py.
#include "../../src/plugins/motion/MotionCore.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <chrono>

struct Icon { const psb::Value *v; int w, h; double ox, oy; std::vector<uint8_t> px, pm; bool loaded = false; };

int main(int argc, char **argv) {
	if (argc < 5) { fprintf(stderr, "pakai: motion_test BERKAS.mtn OBJEK LABEL OUTDIR t1 t2 ...\n"); return 2; }
	std::ifstream f(argv[1], std::ios::binary);
	std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	auto t0 = std::chrono::steady_clock::now();
	psb::File file;
	if (!file.load(d.data(), d.size())) { printf("GAGAL parse: %s\n", file.error().c_str()); return 1; }
	double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	printf("parse %zu byte dalam %.1f ms\n", d.size(), ms);

	const psb::Value &r = file.root;
	int W = (int)r.get("screenSize")->get("width")->integer(), H = (int)r.get("screenSize")->get("height")->integer();
	std::map<std::string, Icon> icons;
	const psb::Value *src = r.get("source");
	for (size_t g = 0; g < src->o.size(); g++) {
		const psb::Value *ic = src->o[g].second.get("icon"); if (!ic) continue;
		for (size_t k = 0; k < ic->o.size(); k++) {
			const psb::Value &v = ic->o[k].second; Icon I; I.v = &v;
			I.w = (int)v.get("width")->integer(); I.h = (int)v.get("height")->integer();
			I.ox = v.get("originX")->num(); I.oy = v.get("originY")->num();
			icons["src/" + src->o[g].first + "/" + ic->o[k].first] = I;
		}
	}
	const psb::Value *motionV = r.get("object")->get(argv[2])->get("motion")->get(argv[3]);
	const psb::Value *layers = motionV->get("layer");
	printf("canvas %dx%d, %zu ikon\n", W, H, icons.size());

	auto loadIcon = [&](Icon &I) {
		if (I.loaded) return true;
		const psb::Value *px = I.v->get("pixel"); const uint8_t *p; size_t n;
		if (!px || px->t != psb::Value::Res || !file.resource(px->r, p, n)) return false;
		if (!psb::rlDecode(p, n, (size_t)I.w * I.h * 4, I.px)) return false;
		I.pm = I.px;   // salinan premultiplied: c' = MULDIV255(c, a)
		for (size_t k = 0; k < I.pm.size(); k += 4) {
			unsigned a = I.pm[k + 3];
			for (int q = 0; q < 3; q++) { unsigned tmp = I.pm[k + q] * a + 128; I.pm[k + q] = (uint8_t)(((tmp >> 8) + tmp) >> 8); }
		}
		I.loaded = true; return true;
	};

	for (int a = 5; a < argc; a++) {
		double t = atof(argv[a]);
		motion::Mat origin = {{1, 0, W / 2.0}, {0, 1, H / 2.0}};
		std::vector<motion::DrawCmd> cmds;
		auto io = [&](const std::string &s, double &ox, double &oy) { auto it = icons.find(s); if (it == icons.end()) return false; ox = it->second.ox; oy = it->second.oy; return true; };
		motion::collect(*layers, t, origin, io, cmds);
		if (getenv("MOTION_DEBUG")) for (size_t c = 0; c < cmds.size(); c++) {
			const motion::DrawCmd &D = cmds[c];
			printf("CMD %s | %.9f %.9f %.9f | %.9f %.9f %.9f | opa %.9f\n", D.src.c_str(), D.m[0][0], D.m[0][1], D.m[0][2], D.m[1][0], D.m[1][1], D.m[1][2], D.opacity);
		}
		std::vector<uint8_t> canvas((size_t)W * H * 4);
		for (size_t k = 0; k < canvas.size(); k += 4) { canvas[k] = canvas[k+1] = canvas[k+2] = 0; canvas[k+3] = 255; }   // RGBA, hitam buram
		for (size_t c = 0; c < cmds.size(); c++) {
			Icon &I = icons[cmds[c].src]; if (!loadIcon(I)) { printf("ikon %s gagal dimuat\n", cmds[c].src.c_str()); return 1; }
			const motion::DrawCmd &D = cmds[c];
			double A = D.m[0][0], B = D.m[0][1], TX = D.m[0][2], C = D.m[1][0], Dd = D.m[1][1], TY = D.m[1][2];
			double det = A * Dd - B * C; if (std::fabs(det) < 1e-9) continue;
			double inv[6] = { Dd / det, -B / det, (B * TY - Dd * TX) / det, -C / det, A / det, (C * TX - A * TY) / det };
			for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
				double xin = inv[0] * (x + 0.5) + inv[1] * (y + 0.5) + inv[2], yin = inv[3] * (x + 0.5) + inv[4] * (y + 0.5) + inv[5];
				if (xin < 0 || xin >= I.w || yin < 0 || yin >= I.h) continue;
				xin -= 0.5; yin -= 0.5; int x0 = (int)std::floor(xin), y0 = (int)std::floor(yin); double dx = xin - x0, dy = yin - y0;
				int xa = x0 < 0 ? 0 : (x0 > I.w - 1 ? I.w - 1 : x0), xb = x0 + 1 < 0 ? 0 : (x0 + 1 > I.w - 1 ? I.w - 1 : x0 + 1);
				int ya = y0 < 0 ? 0 : (y0 > I.h - 1 ? I.h - 1 : y0), yb = y0 + 1 < 0 ? 0 : (y0 + 1 > I.h - 1 ? I.h - 1 : y0 + 1);
				double ch[4];
				for (int q = 0; q < 4; q++) {
					double v1 = I.pm[((size_t)ya * I.w + xa) * 4 + q] * (1 - dx) + I.pm[((size_t)ya * I.w + xb) * 4 + q] * dx;
					double v2 = I.pm[((size_t)yb * I.w + xa) * 4 + q] * (1 - dx) + I.pm[((size_t)yb * I.w + xb) * 4 + q] * dx;
					ch[q] = v1 + dy * (v2 - v1);
				}
				// meniru PIL: kanal hasil bilinear dipotong ke uint8, alpha dikali opacity (dipotong), lalu alpha_composite integer
				int sb = (int)ch[0], sg = (int)ch[1], sr = (int)ch[2], sa = (int)ch[3];   // piksel ikon = B,G,R,A (premultiplied)
				if (sa > 0 && sa < 255) {            // un-premultiply seperti PIL (RGBa -> RGBA)
					auto up = [&](int c) { int v = (255 * c) / sa; return v > 255 ? 255 : v; };
					sb = up(sb); sg = up(sg); sr = up(sr);
				}
				if (D.opacity < 0.999) sa = (int)(sa * D.opacity);
				if (sa <= 0) continue;
				uint8_t *dst = &canvas[((size_t)y * W + x) * 4];
				// kanvas selalu buram (a=255): coef1 = sa*128, coef2 = 255*128 - coef1 (PRECISION = 7)
				unsigned coef1 = (unsigned)sa * 128u, coef2 = 255u * 128u - coef1;
				auto div255 = [](unsigned a) { return ((a >> 8) + a) >> 8; };
				unsigned tr = (unsigned)sr * coef1 + (unsigned)dst[0] * coef2, tg = (unsigned)sg * coef1 + (unsigned)dst[1] * coef2, tb = (unsigned)sb * coef1 + (unsigned)dst[2] * coef2;
				dst[0] = (uint8_t)(div255(tr + (0x80u << 7)) >> 7);
				dst[1] = (uint8_t)(div255(tg + (0x80u << 7)) >> 7);
				dst[2] = (uint8_t)(div255(tb + (0x80u << 7)) >> 7);
			}
		}
		char path[512]; snprintf(path, sizeof path, "%s/t_%g.raw", argv[4], t);
		std::vector<uint8_t> rgb((size_t)W * H * 3);
		for (size_t k = 0; k < (size_t)W * H; k++) { rgb[k*3] = canvas[k*4]; rgb[k*3+1] = canvas[k*4+1]; rgb[k*3+2] = canvas[k*4+2]; }
		FILE *o = fopen(path, "wb"); fwrite(rgb.data(), 1, rgb.size(), o); fclose(o);
		printf("t=%g: %zu perintah gambar -> %s\n", t, cmds.size(), path);
	}
	return 0;
}
