// [k2-S34] Rasterisasi kecil untuk pengganti layerExDraw (color picker: cincin hue, kursor, segitiga gradasi). BGRA/ARGB lurus.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <vector>
#include <algorithm>
namespace k2gdi {
struct Buf { uint8_t *p; ptrdiff_t pitch; int w, h; };
inline void blend(uint32_t &d, uint32_t s, double cov) {
	int sa = (int)((s >> 24) * std::min(1.0, std::max(0.0, cov)) + 0.5); if (sa <= 0) return;
	int da = d >> 24, ra = sa + da * (255 - sa) / 255; uint32_t r = (uint32_t)ra << 24;
	for (int sh = 0; sh < 24; sh += 8) r |= (uint32_t)((((s >> sh) & 255) * sa + ((d >> sh) & 255) * da * (255 - sa) / 255) / std::max(ra, 1)) << sh;
	d = r;
}
inline uint32_t mix3(uint32_t a, uint32_t b, uint32_t c, double u, double v, double w) {
	uint32_t r = 0;
	for (int sh = 0; sh < 32; sh += 8) r |= (uint32_t)(std::min(255.0, std::max(0.0, ((a >> sh) & 255) * u + ((b >> sh) & 255) * v + ((c >> sh) & 255) * w)) + 0.5) << sh;
	return r;
}
// Cincin r0..r1 (r0<=0 = cakram). stops = (sudut radian, warna); satu stop = warna rata.
inline void ring(const Buf &b, double cx, double cy, double r0, double r1, std::vector<std::pair<double, uint32_t> > stops) {
	if (stops.empty() || r1 <= 0) return;
	std::sort(stops.begin(), stops.end());
	const double TAU = 6.283185307179586;
	const int y0 = std::max(0, (int)(cy - r1 - 1)), y1 = std::min(b.h - 1, (int)(cy + r1 + 1));
	const int x0 = std::max(0, (int)(cx - r1 - 1)), x1 = std::min(b.w - 1, (int)(cx + r1 + 1));
	for (int y = y0; y <= y1; y++) {
		uint32_t *line = reinterpret_cast<uint32_t *>(b.p + b.pitch * y);
		for (int x = x0; x <= x1; x++) {
			const double dx = x + 0.5 - cx, dy = y + 0.5 - cy, d = std::sqrt(dx * dx + dy * dy);
			double cov = std::min(1.0, r1 - d + 0.5); if (r0 > 0) cov = std::min(cov, d - r0 + 0.5);
			if (cov <= 0) continue;
			uint32_t col = stops[0].second;
			if (stops.size() > 1) {
				double a = std::atan2(dy, dx); size_t n = stops.size(), i = 0;
				while (i < n && stops[i].first <= a) i++;
				const std::pair<double, uint32_t> &hi = stops[i % n], &lo = stops[(i + n - 1) % n];
				double span = hi.first - lo.first; if (span <= 0) span += TAU;
				double t = a - lo.first; if (t < 0) t += TAU;
				t = std::min(1.0, t / span);
				col = mix3(lo.second, hi.second, 0, 1 - t, t, 0);
			}
			blend(line[x], col, cov);
		}
	}
}
// Segitiga gradasi (interpolasi barisentrik), tepi dihaluskan.
inline void triangle(const Buf &b, const double *p, const uint32_t *c) {
	const double area = (p[2] - p[0]) * (p[5] - p[1]) - (p[4] - p[0]) * (p[3] - p[1]);
	if (std::fabs(area) < 1e-6) return;
	double len[3];
	for (int i = 0; i < 3; i++) { int j = (i + 1) % 3, k = (i + 2) % 3; len[i] = std::hypot(p[k * 2] - p[j * 2], p[k * 2 + 1] - p[j * 2 + 1]); }
	const int y0 = std::max(0, (int)std::min(p[1], std::min(p[3], p[5])) - 1), y1 = std::min(b.h - 1, (int)std::max(p[1], std::max(p[3], p[5])) + 1);
	const int x0 = std::max(0, (int)std::min(p[0], std::min(p[2], p[4])) - 1), x1 = std::min(b.w - 1, (int)std::max(p[0], std::max(p[2], p[4])) + 1);
	for (int y = y0; y <= y1; y++) {
		uint32_t *line = reinterpret_cast<uint32_t *>(b.p + b.pitch * y);
		for (int x = x0; x <= x1; x++) {
			const double px = x + 0.5, py = y + 0.5; double w[3], cov = 1;
			for (int i = 0; i < 3; i++) {
				int j = (i + 1) % 3, k = (i + 2) % 3;
				w[i] = ((p[j * 2] - px) * (p[k * 2 + 1] - py) - (p[k * 2] - px) * (p[j * 2 + 1] - py)) / area;
				cov = std::min(cov, w[i] * std::fabs(area) / std::max(len[i], 1e-6) + 0.5);
			}
			if (cov <= 0) continue;
			double u = std::max(0.0, w[0]), v = std::max(0.0, w[1]), t = std::max(0.0, w[2]), s = u + v + t;
			blend(line[x], mix3(c[0], c[1], c[2], u / s, v / s, t / s), cov);
		}
	}
}
}
