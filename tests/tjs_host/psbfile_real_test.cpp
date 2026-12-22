// Uji nyata: muat berkas PSB (mis. .scn/.mtn) dengan psb::File, konversi lewat psbtjs::convert, lalu cetak "kanonik" pohonnya (kunci terurut)
// supaya bisa dibandingkan dengan pembaca Python (psbref/psb.py) -> md5 harus sama.   Pakai: psbfile_real_test berkas [--dump]
#include "tjsCommHead.h"
#include "tjs.h"
#include "tjsError.h"
#include "tjsMessage.h"
#include "motion/PsbToTjs.h"
#include <cstdio>
#include <cstring>
#include <chrono>
#include <algorithm>
#include <fstream>
#include <iterator>
using namespace TJS;
namespace TJS { void TJSReleaseRegex(){}  void TVPConsoleLog(const tjs_char*m){ } }
ttstr TVPGetMessageByLocale(const std::string &k){ return ttstr(); }
unsigned int TVPGetRoughTickCount32(){ return 0; }

static std::string hex64(double d) { uint64_t u; memcpy(&u, &d, 8); char b[20]; snprintf(b, sizeof b, "%016llx", (unsigned long long)u); return b; }
static void canon(const psb::File &f, const psb::Value &v, std::string &o) {
	switch (v.t) {
	case psb::Value::Bool: o += v.b ? "B1" : "B0"; break;
	case psb::Value::Int: o += "I" + std::to_string((long long)v.i); break;
	case psb::Value::Real: o += "R" + hex64(v.d); break;
	case psb::Value::Str: o += "S" + std::to_string(v.s.size()) + ":" + v.s; break;
	case psb::Value::Res: { const uint8_t *p = nullptr; size_t n = 0; f.resource(v.r, p, n); o += "X" + std::to_string(n); break; }
	case psb::Value::Arr: o += "["; for (size_t i = 0; i < v.a.size(); i++) { canon(f, v.a[i], o); o += ","; } o += "]"; break;
	case psb::Value::Obj: { std::vector<size_t> ix(v.o.size()); for (size_t i = 0; i < ix.size(); i++) ix[i] = i;
		std::sort(ix.begin(), ix.end(), [&](size_t a, size_t b) { return v.o[a].first < v.o[b].first; });
		o += "{"; for (size_t k : ix) { o += std::to_string(v.o[k].first.size()) + ":" + v.o[k].first + "="; canon(f, v.o[k].second, o); o += ";"; } o += "}"; break; }
	default: o += "N"; break;
	}
}
static size_t countNodes(const psb::Value &v) { size_t n = 1; for (auto &e : v.a) n += countNodes(e); for (auto &e : v.o) n += countNodes(e.second); return n; }
static size_t countVar(const tTJSVariant &t, int depth = 0) {   // jumlah simpul pada hasil TJS
	if (t.Type() != tvtObject) return 1;
	iTJSDispatch2 *d = t.AsObjectNoAddRef(); size_t n = 1;
	tTJSVariant cnt; if (TJS_SUCCEEDED(d->PropGet(0, TJS_W("count"), NULL, &cnt, d)) && cnt.Type() == tvtInteger) {   // Array
		for (tjs_int i = 0; i < (tjs_int)cnt; i++) { tTJSVariant e; d->PropGetByNum(0, i, &e, d); n += countVar(e, depth + 1); } return n; }
	return n;   // Dictionary dihitung terpisah lewat jumlah node asli
}
int main(int argc, char **argv) {
	std::ifstream in(argv[1], std::ios::binary); std::vector<uint8_t> buf((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	psb::File f; auto t0 = std::chrono::steady_clock::now();
	if (!f.load(&buf[0], buf.size())) { printf("GAGAL load: %s\n", f.error().c_str()); return 1; }
	auto t1 = std::chrono::steady_clock::now();
	tTJSVariant r = psbtjs::convert(f, f.root);
	auto t2 = std::chrono::steady_clock::now();
	std::string c; canon(f, f.root, c);
	fprintf(stderr, "load %.1f ms, konversi TJS %.1f ms, simpul PSB=%zu, tipe hasil=%d\n", std::chrono::duration<double, std::milli>(t1 - t0).count(), std::chrono::duration<double, std::milli>(t2 - t1).count(), countNodes(f.root), (int)r.Type());
	if (argc > 2 && !strcmp(argv[2], "--dump")) fwrite(c.data(), 1, c.size(), stdout);
	return 0;
}
