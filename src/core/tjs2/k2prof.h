// [k2prof] SEMENTARA: waktu sendiri (tanpa anak) per fungsi skrip ("fn") dan per panggilan method bernama (".x").
// Hanya thread utama; direset tiap frame; dicetak hanya saat frame macet.
#ifndef K2PROF_H
#define K2PROF_H
#include "tjsCommHead.h"
#include "tjsString.h"
#include "k2perf.h"
#include <unordered_map>
#include <vector>
#include <algorithm>

namespace k2perf {
struct Stat { long long us = 0; int n = 0; bool method = false; TJS::ttstr name; };
struct Prof { bool on = false; long long child = 0; std::unordered_map<const void*, Stat> map; };
inline Prof &prof() { static thread_local Prof p; return p; }

template <class NameFn> struct Timed {
	const void *key; bool method; NameFn fn; long long t0, saved; bool active;
	Timed(const void *k, bool m, NameFn f) : key(k), method(m), fn(f), t0(0), saved(0), active(prof().on) {
		if(active) { saved = prof().child; prof().child = 0; t0 = now(); }
	}
	~Timed() {
		if(!active) return;
		Prof &p = prof();
		long long total = now() - t0, self = total - p.child;
		p.child = saved + total;
		try { Stat &s = p.map[key]; if(!s.n) { s.name = fn(); s.method = method; } s.us += self; s.n++; } catch(...) {}
	}
};

// Kosongkan tabel; bila slow, kembalikan 12 teratas (>= 10 ms) sebagai satu baris.
inline TJS::ttstr profTake(bool slow) {
	Prof &p = prof(); p.on = true;
	TJS::ttstr out;
	if(slow) {
		std::vector<const Stat*> v;
		for(auto &kv : p.map) if(kv.second.us >= 10000) v.push_back(&kv.second);
		std::sort(v.begin(), v.end(), [](const Stat *a, const Stat *b) { return a->us > b->us; });
		if(v.size() > 12) v.resize(12);
		for(const Stat *s : v) {
			char buf[48]; snprintf(buf, sizeof(buf), "=%lldms/%d", s->us / 1000, s->n);
			out += TJS::ttstr(s->method ? " | ." : " | fn ") + s->name + TJS::ttstr(buf);
		}
	}
	p.map.clear();
	return out;
}
} // namespace k2perf
#endif
