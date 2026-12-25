// [k2perf] SEMENTARA: pengukur waktu untuk mencari penyebab macet (save/load/menu). Tidak mengubah perilaku.
// Waktu bersifat inklusif: mis. "skripfile" bisa mencakup "gambar" yang dipanggil dari dalamnya.
#ifndef K2PERF_H
#define K2PERF_H
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>

namespace k2perf {
enum Cat { GAMBAR, SIMPANGAMBAR, PILED, SKRIPFILE, SIMPANDATA, CARIFILE, TULISLOG, EXCDUMP, TULISBERKAS, NCAT };
struct Slot { std::atomic<long long> us; std::atomic<int> n; };
inline Slot *slots() { static Slot s[NCAT]; return s; }   // statis: mulai dari nol
inline long long now() {
	return std::chrono::duration_cast<std::chrono::microseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct Scope {
	Cat c; long long t0;
	explicit Scope(Cat cat) : c(cat), t0(now()) {}
	~Scope() { slots()[c].us += now() - t0; slots()[c].n++; }
};
// Panggil sekali per frame dari thread utama. Mengembalikan true + teks bila frame sebelumnya > ambang.
inline bool frame(std::string &out, long long thresholdUs = 50000) {   // [k2-S44] diturunkan untuk menangkap drop kecil
	static long long last = 0;
	static const char *nama[NCAT] = { "gambar", "simpangambar", "piledCopy", "skripfile", "simpandata", "carifile", "tulislog", "excdump", "tulisberkas" };
	long long t = now(), gap = last ? t - last : 0;
	last = t;
	bool slow = gap > thresholdUs;
	if(slow) out = "[k2perf] macet " + std::to_string(gap / 1000) + "ms |";
	for(int i = 0; i < NCAT; i++) {
		long long us = slots()[i].us.exchange(0); int n = slots()[i].n.exchange(0);
		if(slow && n) out += std::string(" ") + nama[i] + "=" + std::to_string(us / 1000) + "ms/" + std::to_string(n);
	}
	return slow;
}
} // namespace k2perf
#endif
