// [k2perf] SEMENTARA: pengukur waktu untuk mencari penyebab macet (save/load/menu). Tidak mengubah perilaku.
// Waktu bersifat inklusif: mis. "skripfile" bisa mencakup "gambar" yang dipanggil dari dalamnya.
#ifndef K2PERF_H
#define K2PERF_H
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <map>

namespace k2perf {
enum Cat { GAMBAR, SIMPANGAMBAR, PILED, SKRIPFILE, SIMPANDATA, CARIFILE, TULISLOG, EXCDUMP, TULISBERKAS, SKALA, GABUNG, WARP, UNGGAH, MESIN, AMVFRAME, MOTION, NCAT };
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
// [k2-S66] jumlah piksel tujuan yang digabung sejak frame sebelumnya
inline std::atomic<long long> &gabungPx() { static std::atomic<long long> v; return v; }
// [k2-S67] SEMENTARA: permintaan gambar ulang layer yang luas (hanya thread utama)
inline std::map<std::string, int> &upd() { static std::map<std::string, int> m; return m; }
inline void noteUpdate(const std::string &layer, int x, int y, int w, int h, const char *via, bool visible) {
	if((long long)w * h < 500000 || upd().size() > 64) return;
	char t[96];
	std::snprintf(t, sizeof t, " %dx%d@%d,%d %s v%d", w, h, x, y, via, visible ? 1 : 0);
	upd()[layer + t]++;
}
// [k2-S46] rincian operasi gambar lambat (hanya thread utama), mis. "[skala 800x1200>600x900 23ms]"
inline std::string &notes() { static std::string s; return s; }
struct Draw {
	Cat c; const char *tag; int sw, sh, dw, dh; long long t0;
	Draw(Cat cat, const char *tg, int a, int b, int d, int e) : c(cat), tag(tg), sw(a), sh(b), dw(d), dh(e), t0(now()) {}
	~Draw() {
		long long us = now() - t0; slots()[c].us += us; slots()[c].n++;
		if(c == GABUNG) gabungPx() += (long long)dw * dh;
		if(us >= 8000 && notes().size() < 600)
			notes() += std::string(" [") + tag + " " + std::to_string(sw) + "x" + std::to_string(sh) + ">" +
				std::to_string(dw) + "x" + std::to_string(dh) + " " + std::to_string(us / 1000) + "ms]";
	}
};
// [k2-S62] ringkasan tiap 3 detik selama video .amv berjalan (diisi frame(), dicatat pemanggil bila tidak kosong)
inline std::string &amvSummary() { static std::string s; return s; }
inline void amvWindow(const long long *us, const int *n, long long gap, const char *const *nama) {
	static long long wall = 0, sum[NCAT]; static int cnt[NCAT], loops = 0;
	wall += gap; loops++;
	for(int i = 0; i < NCAT; i++) { sum[i] += us[i]; cnt[i] += n[i]; }
	if(wall < 3000000) return;
	const int f = cnt[AMVFRAME];
	if(f >= 10) {   // jendela tanpa video dibuang diam-diam
		std::string &o = amvSummary();
		o = "[k2perf] amv " + std::to_string(wall / 1000) + "ms: frameAmv=" + std::to_string(f) +
			" putaran=" + std::to_string(loops) + " | rata2 ms per frameAmv: total=" + std::to_string(wall / 1000 / f) +
			" luarMesin=" + std::to_string((wall - sum[MESIN]) / 1000 / f);
		for(int i = 0; i < NCAT; i++)
			if(cnt[i]) o += std::string(" ") + nama[i] + "=" + std::to_string(sum[i] / 1000 / f);
	}
	wall = 0; loops = 0;
	for(int i = 0; i < NCAT; i++) { sum[i] = 0; cnt[i] = 0; }
}
// Panggil sekali per frame dari thread utama. Mengembalikan true + teks bila frame sebelumnya > ambang.
inline bool frame(std::string &out, long long thresholdUs = 50000) {   // [k2-S44] diturunkan untuk menangkap drop kecil
	static long long last = 0;
	static const char *nama[NCAT] = { "gambar", "simpangambar", "piledCopy", "skripfile", "simpandata", "carifile", "tulislog", "excdump", "tulisberkas", "skala", "gabung", "warp", "unggah", "mesin", "amv", "motion" };
	long long t = now(), gap = last ? t - last : 0;
	last = t;
	bool slow = gap > thresholdUs;
	if(slow) out = "[k2perf] macet " + std::to_string(gap / 1000) + "ms |";
	long long wus[NCAT]; int wn[NCAT];
	for(int i = 0; i < NCAT; i++) {
		long long us = slots()[i].us.exchange(0); int n = slots()[i].n.exchange(0);
		wus[i] = us; wn[i] = n;
		if(slow && n) out += std::string(" ") + nama[i] + "=" + std::to_string(us / 1000) + "ms/" + std::to_string(n);
	}
	const long long px = gabungPx().exchange(0);
	if(slow) out += " gabungPx=" + std::to_string(px / 1000) + "k";
	static int updFrames = 0;
	if(++updFrames >= 100 && slow) {
		updFrames = 0;
		if(!upd().empty()) {
			out += " upd{";
			for(auto &u : upd()) out += "[" + u.first + " n=" + std::to_string(u.second) + "]";
			out += "}";
			upd().clear();
		}
	}
	amvWindow(wus, wn, gap, nama);
	if(slow) out += notes();
	notes().clear();
	return slow;
}
} // namespace k2perf
#endif
