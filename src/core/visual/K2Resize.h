#pragma once
// [k2-S50] Pengecilan rata-rata area (setara cv::INTER_AREA) untuk piksel 4 kanal 8-bit, dibagi per pita baris.
// OpenCV di build Android hanya memakai 2 thread dan mengabaikan cv::setNumThreads.
// Hanya untuk pengecilan (dw <= sw, dh <= sh). Titik tetap: bobot Q14 per sumbu.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
namespace k2resize {
struct Axis {
	std::vector<int> start, first, count;   // per piksel tujuan: indeks sumber awal, posisi bobot, jumlah bobot
	std::vector<uint32_t> w;                // jumlah bobot tiap piksel tujuan tepat 16384
};
inline Axis makeAxis(int src, int dst) {
	Axis a; a.start.resize(dst); a.first.resize(dst); a.count.resize(dst);
	double scale = (double)src / dst;
	a.w.reserve((size_t)(dst * (scale + 2)));
	for (int d = 0; d < dst; d++) {
		double lo = d * scale, hi = std::min(lo + scale, (double)src);
		int s0 = (int)std::floor(lo), s1 = std::min((int)std::ceil(hi), src);
		a.start[d] = s0; a.first[d] = (int)a.w.size(); a.count[d] = s1 - s0;
		// pembulatan atas jumlah kumulatif: total selalu 16384 dan tidak ada bobot negatif
		long prev = 0;
		for (int s = s0; s < s1; s++) {
			long cum = s == s1 - 1 ? 16384 : std::lround((std::min(hi, s + 1.0) - lo) / (hi - lo) * 16384);
			a.w.push_back((uint32_t)(cum - prev)); prev = cum;
		}
	}
	return a;
}
// satu baris sumber -> baris antara 16-bit (nilai x 256)
inline void horizontal(const uint8_t *s, uint16_t *out, const Axis &x, int dw) {
	for (int d = 0; d < dw; d++) {
		const uint8_t *p = s + (size_t)x.start[d] * 4;
		const uint32_t *w = &x.w[x.first[d]];
		uint32_t c0 = 32, c1 = 32, c2 = 32, c3 = 32;
		for (int k = 0, n = x.count[d]; k < n; k++, p += 4) {
			c0 += p[0] * w[k]; c1 += p[1] * w[k]; c2 += p[2] * w[k]; c3 += p[3] * w[k];
		}
		out[d * 4] = (uint16_t)(c0 >> 6); out[d * 4 + 1] = (uint16_t)(c1 >> 6);
		out[d * 4 + 2] = (uint16_t)(c2 >> 6); out[d * 4 + 3] = (uint16_t)(c3 >> 6);
	}
}
inline void band(const uint8_t *src, ptrdiff_t spitch, uint8_t *dst, ptrdiff_t dpitch,
		const Axis &x, const Axis &y, int dw, int y0, int y1) {
	const int n = dw * 4;
	std::vector<uint16_t> row(n);
	std::vector<uint32_t> acc(n);
	int cached = -1;   // baris sumber di perbatasan dipakai dua baris tujuan
	for (int d = y0; d < y1; d++) {
		std::fill(acc.begin(), acc.end(), 1u << 21);
		for (int k = 0; k < y.count[d]; k++) {
			int sy = y.start[d] + k;
			if (sy != cached) { horizontal(src + sy * spitch, row.data(), x, dw); cached = sy; }
			const uint32_t w = y.w[y.first[d] + k];
			const uint16_t *r = row.data(); uint32_t *a = acc.data();
			for (int i = 0; i < n; i++) a[i] += r[i] * w;
		}
		uint8_t *o = dst + d * dpitch;
		for (int i = 0; i < n; i++) o[i] = (uint8_t)(acc[i] >> 22);
	}
}
// run(jumlahTugas, fungsi(int)) menjalankan semua tugas lalu kembali (TVPExecThreadTask)
template <class Run>
inline bool areaDown(const uint8_t *src, ptrdiff_t spitch, int sw, int sh,
		uint8_t *dst, ptrdiff_t dpitch, int dw, int dh, int threads, Run run) {
	if (dw <= 0 || dh <= 0 || dw > sw || dh > sh) return false;
	const Axis x = makeAxis(sw, dw), y = makeAxis(sh, dh);
	// pita lebih banyak daripada thread supaya inti cepat mengambil lebih banyak (HP big.LITTLE)
	int tasks = std::max(1, std::min(threads * 3, dh / 8));
	if (threads <= 1) tasks = 1;
	run(tasks, [&](int i) { band(src, spitch, dst, dpitch, x, y, dw, dh * i / tasks, dh * (i + 1) / tasks); });
	return true;
}
}
