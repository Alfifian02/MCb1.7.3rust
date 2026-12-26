#pragma once
// [k2-S54] Tiruan efek api gfxEffect.dll (aslinya tertutup, algoritmanya TIDAK diketahui). Model: medan panas yang
// naik, didinginkan peta derau yang ikut bergeser, diberi goyangan samping. Warna = tabel 256 entri dari skrip game.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
namespace k2fire {
struct Fire {
	int tw = 0, th = 0, W = 0, H = 0, scale = 1;
	float cooling = 1.0f;   // pengali kekuatan pendinginan (1 = api mencapai ~55% tinggi di atas benih)
	uint32_t tick = 0;
	std::vector<float> heat, next, seed, noise;
	enum { NW = 256, NH = 256 };

	void resize(int w, int h) {
		tw = w; th = h; tick = 0;
		scale = std::max(1, (std::max(w, h) + 255) / 256);
		W = w / scale + 2; H = h / scale + 2;
		heat.assign((size_t)W * H, 0); next = heat; seed = heat;
		// derau halus yang menyambung di tepi: acak lalu dikaburkan 3x
		noise.resize(NW * NH);
		uint32_t r = 0x9E3779B9u;
		for (float &v : noise) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; v = (r & 1023) / 1023.0f; }
		std::vector<float> t(noise.size());
		for (int pass = 0; pass < 3; pass++) {
			for (int y = 0; y < NH; y++) for (int x = 0; x < NW; x++) {
				float s = 0;
				for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) s += noise[((y + dy) & (NH - 1)) * NW + ((x + dx) & (NW - 1))];
				t[y * NW + x] = s / 9;
			}
			noise.swap(t);
		}
		float lo = 1, hi = 0;
		for (float v : noise) { lo = std::min(lo, v); hi = std::max(hi, v); }
		for (float &v : noise) v = (v - lo) / (hi - lo);
	}
	void clearSeed() { std::fill(seed.begin(), seed.end(), 0.0f); }
	// gambar benih BGRA; panas = kecerahan x alpha; (ox,oy) posisi di lapisan tujuan
	void setSeed(const uint8_t *p, ptrdiff_t pitch, int sw, int sh, int ox, int oy) {
		clearSeed();
		for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
			float sum = 0;
			for (int j = 0; j < scale; j++) for (int i = 0; i < scale; i++) {
				const int sx = x * scale + i - ox, sy = y * scale + j - oy;
				if (sx < 0 || sy < 0 || sx >= sw || sy >= sh) continue;
				const uint8_t *q = p + (ptrdiff_t)sy * pitch + (size_t)sx * 4;
				sum += std::max(std::max(q[0], q[1]), q[2]) * q[3] / 255.0f;
			}
			seed[(size_t)y * W + x] = sum / (scale * scale);
		}
	}
	float n(int x, int y) const { return noise[(y & (NH - 1)) * NW + (x & (NW - 1))]; }
	void step() {
		if (heat.empty()) return;
		tick++;
		const int rise = std::max(1, H / 110);
		const float cool = cooling * 255.0f * rise / (H * 0.55f);
		const float sway = 0.45f + W / 320.0f;
		for (int y = 0; y < H; y++) {
			const int sy = y + rise;
			for (int x = 0; x < W; x++) {
				float v = 0;
				if (sy < H) {
					const float fx = x + (n(x / 2 + 71, (y + (int)tick * rise) / 2) - 0.5f) * 2 * sway;   // derau frekuensi rendah: lidah api halus
					const int x0 = (int)std::floor(fx); const float a = fx - x0;
					auto at = [&](int xx, int yy) { return xx < 0 || xx >= W ? 0.0f : heat[(size_t)std::min(yy, H - 1) * W + xx]; };
					const float mid = at(x0, sy) * (1 - a) + at(x0 + 1, sy) * a;
					v = (mid * 4 + at(x0 - 1, sy) + at(x0 + 1, sy) + at(x0, sy + 1) + at(x0, sy - 1)) / 8;
					v -= cool * 2 * n(x * 3, (y + (int)tick * rise) * 3);
				}
				const float s = seed[(size_t)y * W + x];
				if (s > 0) v = std::max(v, s * (0.82f + 0.36f * n(x * 7 + (int)tick * 3, y * 7 + (int)tick * 5)));
				next[(size_t)y * W + x] = v > 0 ? std::min(v, 255.0f) : 0.0f;
			}
		}
		// kaburkan mendatar 1-2-1 supaya tepi tidak bergerigi (benih tidak perlu: ditimpa ulang tiap siklus)
		for (int pass = 0; pass < 2; pass++) for (int y = 0; y < H; y++) {
			float *r = &next[(size_t)y * W], prev = r[0];
			for (int x = 1; x < W - 1; x++) { const float c = r[x]; r[x] = (prev + 2 * c + r[x + 1]) / 4; prev = c; }
		}
		heat.swap(next);
	}
	// tulis baris y0..y1-1 lapisan tujuan (BGRA) memakai tabel warna; bilinear dari resolusi simulasi
	void render(uint8_t *dst, ptrdiff_t pitch, const uint32_t lut[256], int y0, int y1) const {
		const float inv = 1.0f / scale;
		for (int y = y0; y < y1; y++) {
			const float fy = std::max(0.0f, (y + 0.5f) * inv - 0.5f);
			const int iy = std::min((int)fy, H - 2); const float by = fy - iy;
			const float *r0 = &heat[(size_t)iy * W], *r1 = r0 + W;
			uint32_t *o = reinterpret_cast<uint32_t *>(dst + (ptrdiff_t)y * pitch);
			for (int x = 0; x < tw; x++) {
				const float fx = std::max(0.0f, (x + 0.5f) * inv - 0.5f);
				const int ix = std::min((int)fx, W - 2); const float bx = fx - ix;
				const float a = r0[ix] + (r0[ix + 1] - r0[ix]) * bx, b = r1[ix] + (r1[ix + 1] - r1[ix]) * bx;
				o[x] = lut[(int)(a + (b - a) * by) & 255];
			}
		}
	}
};
}
