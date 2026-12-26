// g++ -std=c++14 -O2 -Isrc/plugins tests/tjs_host/amv_test.cpp -lz -o amv_test && ./amv_test berkas.amv [nomor keluaran.bgra]
#include "amv/AMVDecoder.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
int main(int argc, char **argv) {
	FILE *fp = fopen(argv[1], "rb"); if (!fp) return 1;
	fseek(fp, 0, SEEK_END); std::vector<uint8_t> b(ftell(fp)); rewind(fp);
	if (fread(b.data(), 1, b.size(), fp) != b.size()) return 1;
	fclose(fp);
	amv::Decoder d; if (!d.init(b.data(), b.size())) return 2;
	auto run = [](int n, const std::function<void(int)> &f) { for (int i = 0; i < n; i++) f(i); };
	size_t o = d.header.size; int k = 0, bad = 0; double tot = 0, worst = 0; amv::Frame f;
	std::vector<uint8_t> first;
	while (o + 8 <= b.size()) {
		const size_t sz = amv::u32(&b[o + 4]);
		if (sz > b.size() - o - 8) break;   // berkas terpotong
		if (first.empty()) first.assign(&b[o + 8], &b[o + 8] + sz);
		auto t = std::chrono::steady_clock::now();
		if (!d.decode(&b[o + 8], sz, f, 8, run)) bad++;
		const double e = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() * 1000;
		tot += e; if (e > worst) worst = e;
		if (argc > 3 && k == atoi(argv[2])) { FILE *w = fopen(argv[3], "wb"); fwrite(f.bgra.data(), 1, f.bgra.size(), w); fclose(w); }
		o += 8 + sz; k++;
	}
	if (!k) return 3;
	printf("tipe %d: %d frame, gagal %d, rata2 %.1f ms, terburuk %.1f ms (1 inti)\n", d.header.type, k, bad, tot / k, worst);
	unsigned r = 1;   // data dipotong/diacak tidak boleh membaca di luar batas
	for (int i = 0; i < 100; i++) {
		std::vector<uint8_t> q = first; r = r * 1103515245 + 12345;
		if (i & 1) q.resize(r % q.size()); else for (int j = 0; j < 8; j++) { r = r * 1103515245 + 12345; q[r % q.size()] ^= r >> 16; }
		std::vector<uint8_t> exact(q.begin(), q.end());
		d.decode(exact.data(), exact.size(), f, 1, run);
	}
	puts("data rusak: aman"); return bad ? 4 : 0;
}
